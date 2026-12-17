"""The smoker display's controls (firmware/display): checked here, then carried out on the controller's own entities.

The display doesn't need Home Assistant's "Allow the device to perform Home Assistant actions" (that switch allows
every action in Home Assistant, so a display whose firmware was replaced over its USB port could unlock a door).
Instead it fires esphome.smoker_display events, which any ESPHome device may fire without that switch, and this
module carries out a fixed set of commands:

* set_target (value): the pit target, kept within the controller's own pit target range;
* press (button): pause_program, resume_program, turn_the_grill_off, turn_the_grill_on (on and off still take the
  controller's two presses);
* toggle (food 1-6, what wrapped|pulled): a food's Wrapped or Pulled switch;
* fuel_full: "I topped up the hopper" (the controller's fuel_refilled action at 100 %, straight over its API);
* dismiss_alert (tag): the alert was dismissed on the display: fires smoker_display_alert_dismissed with the tag
  (a-z, 0-9, _), and the package clears the phone's copy of that alert.

Each event must be fired inside Home Assistant (by the ESPHome integration, not through the API or a phone's webhook)
and carry the display secret: a random value this integration makes once (.storage/smoker_display_secret). It is
handed only to ESPHome devices running the smoker display's firmware (its ESPHome project), straight over their API
connection (esphome_direct: never through Home Assistant's actions, which the history database records): at start,
when a display registers its set_display_secret action, when it comes back online, and when it sends a command
without the right secret (at most every 30 s), so a display that lost it (reflashed, reset) gets it again. Another
ESPHome device can fire the event but isn't given the secret (unless its firmware reports the display's project name,
which is its own claim: adopted devices are trusted). The events carry the secret, so the package keeps them
out of the history database.
"""

from __future__ import annotations

import hmac
import logging
import math
import re
import secrets
import time
from typing import Any

from homeassistant.const import EVENT_SERVICE_REGISTERED
from homeassistant.core import Event, HomeAssistant, callback
from homeassistant.helpers import device_registry as dr
from homeassistant.helpers import entity_registry as er
from homeassistant.helpers.storage import Store

from .controller_events import fired_inside
from .esphome_direct import CONTROLLER_PROJECT, DISPLAY_PROJECT, async_run_action, async_track_reconnect

_LOGGER = logging.getLogger(__name__)

DATA = "smoker_display_events"
STORE_KEY = "smoker_display_secret"
EVENT = "esphome.smoker_display"
SET_SECRET_ACTION = "set_display_secret"
SET_SECRET_SUFFIX = "_" + SET_SECRET_ACTION
BUTTONS = ("pause_program", "resume_program", "turn_the_grill_off", "turn_the_grill_on")
FOOD_SWITCHES = ("wrapped", "pulled")
DISMISSED_EVENT = "smoker_display_alert_dismissed"
_TAG = re.compile(r"^[a-z0-9_]{1,40}$")


def _slug(text: str) -> str:
    return re.sub(r"[^a-z0-9]+", "_", (text or "").lower()).strip("_")


def smoker_entity(hass: HomeAssistant, domain: str, key: str) -> str | None:
    """The smoker controller's entity for `key` (pit_target, pause_program, food_1_wrapped...), by its entity id or its
    name: never another device's."""
    from .watchdog import is_smoker_device

    devs, ents = dr.async_get(hass), er.async_get(hass)
    fallback = None
    for ent in ents.entities.values():
        if ent.domain != domain or ent.disabled_by is not None or ent.platform != "esphome":
            continue
        if not (ent.entity_id.endswith("_" + key) or _slug(ent.original_name or "") == key):
            continue
        dev = devs.async_get(ent.device_id) if ent.device_id else None
        if dev is not None and is_smoker_device(dev):
            st = hass.states.get(ent.entity_id)
            if st is not None and st.state != "unavailable":
                return ent.entity_id  # a connected unit (paired units pass the change on to each other)
            fallback = fallback or ent.entity_id
    return fallback


def command(data: dict[str, Any]) -> tuple[str, str, str, dict[str, Any]] | None:
    """The action for a display event: (domain, service, entity key, extra data), or None if it isn't one of the
    display's commands. (pure: tested)"""
    cmd = data.get("command")
    if cmd == "set_target":
        try:
            v = float(data.get("value"))
        except (TypeError, ValueError):
            return None
        return ("number", "set_value", "pit_target", {"value": v}) if math.isfinite(v) else None
    if cmd == "press":
        b = data.get("button")
        return ("button", "press", b, {}) if b in BUTTONS else None
    if cmd == "toggle":
        what = data.get("what")
        try:
            n = int(str(data.get("food")))
        except ValueError:
            return None
        return ("switch", "toggle", f"food_{n}_{what}", {}) if 1 <= n <= 6 and what in FOOD_SWITCHES else None
    if cmd == "fuel_full":
        return ("esphome", "fuel_refilled", "", {"percent": 100.0})
    if cmd == "dismiss_alert":
        tag = data.get("tag")
        return ("event", DISMISSED_EVENT, "", {"tag": tag}) if isinstance(tag, str) and _TAG.match(tag) else None
    return None


class DisplayEvents:
    def __init__(self, hass: HomeAssistant) -> None:
        self.hass = hass
        self.store: Store = Store(hass, 1, STORE_KEY, private=True)
        self.secret = ""
        self.unsubs: list = []
        self._pushed_at = -1e9

    async def async_load(self) -> None:
        stored = await self.store.async_load()
        if isinstance(stored, dict) and isinstance(stored.get("secret"), str) and len(stored["secret"]) >= 32:
            self.secret = stored["secret"]
        else:
            self.secret = secrets.token_hex(16)
            await self.store.async_save({"secret": self.secret})

    def check(self, event: Event) -> bool:
        given = event.data.get("secret")
        return (fired_inside(event) and isinstance(given, str) and bool(given)
                and hmac.compare_digest(given.encode(), self.secret.encode()))

    async def async_handle(self, event: Event) -> None:
        if not self.check(event):
            if fired_inside(event):
                # A display that lost the secret (reflashed, reset): hand it over again, at most every 30 s.
                now = time.monotonic()
                if now - self._pushed_at >= 30:
                    self._pushed_at = now
                    _LOGGER.warning("Ignored a smoker display command without the display secret; handing the secret "
                                    "to the smoker display again")
                    self.push_all()
            return
        cmd = command(dict(event.data))
        if cmd is None:
            _LOGGER.debug("Ignored a smoker display event: not one of the display's commands")
            return
        domain, service, key, extra = cmd
        if domain == "event":
            self.hass.bus.async_fire(service, extra, context=event.context)
            return
        if domain == "esphome":
            if not await async_run_action(self.hass, CONTROLLER_PROJECT, service, [extra], first_only=True):
                _LOGGER.warning("The smoker display's %s reached no controller (offline?)", service)
            return
        entity_id = smoker_entity(self.hass, domain, key)
        if entity_id is None:
            _LOGGER.warning("The smoker display asked for %s, but the smoker controller has no such entity", key)
            return
        if domain == "number":
            st = self.hass.states.get(entity_id)
            try:
                lo, hi = float(st.attributes["min"]), float(st.attributes["max"])
            except (AttributeError, KeyError, TypeError, ValueError):
                return  # the controller isn't connected: no range to keep to
            extra = {"value": min(hi, max(lo, extra["value"]))}
        await self.hass.services.async_call(domain, service, {"entity_id": entity_id, **extra}, blocking=False,
                                            context=event.context)

    async def async_push_secret(self) -> None:
        await async_run_action(self.hass, DISPLAY_PROJECT, SET_SECRET_ACTION, [{"secret": self.secret}])

    @callback
    def push_all(self) -> None:
        self.hass.async_create_task(self.async_push_secret())

    @callback
    def _service_registered(self, event: Event) -> None:
        service = event.data.get("service") or ""
        if event.data.get("domain") == "esphome" and service.endswith(SET_SECRET_SUFFIX):
            self.push_all()


async def async_setup_display_events(hass: HomeAssistant) -> DisplayEvents:
    de = hass.data.get(DATA)
    if de is None:
        de = DisplayEvents(hass)
        await de.async_load()
        hass.data[DATA] = de
    async_unload_display_events(hass)
    de.unsubs = [hass.bus.async_listen(EVENT, de.async_handle),
                 hass.bus.async_listen(EVENT_SERVICE_REGISTERED, de._service_registered),
                 async_track_reconnect(hass, DISPLAY_PROJECT, de.push_all)]
    de.push_all()
    return de


def async_unload_display_events(hass: HomeAssistant) -> None:
    de = hass.data.get(DATA)
    if de:
        for unsub in de.unsubs:
            unsub()
        de.unsubs = []
