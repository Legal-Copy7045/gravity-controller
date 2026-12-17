"""The smoker display's controls (firmware/display): checked here, then carried out on the controller's own entities.

The display doesn't need Home Assistant's "Allow the device to perform Home Assistant actions" (that switch allows
every action in Home Assistant, so a display whose firmware was replaced over its USB port could unlock a door).
Instead it fires esphome.smoker_display events, which any ESPHome device may fire without that switch, and this
module carries out a fixed set of commands:

* set_target (value): the pit target, kept within the controller's own pit target range;
* press (button): pause_program, resume_program, turn_the_grill_off, turn_the_grill_on (on and off still take the
  controller's two presses);
* toggle (food 1-6, what wrapped|pulled): a food's Wrapped or Pulled switch.

Each event must be fired inside Home Assistant (by the ESPHome integration, not through the API or a phone's webhook)
and carry the display secret: a random value this integration makes once (.storage/smoker_display_secret) and hands to
every ESPHome device with a `<name>_set_display_secret` action, when it registers that action (on each connection).
Any other ESPHome device can fire the event but doesn't know the secret. The events carry the secret, so the package
keeps them out of the history database.
"""

from __future__ import annotations

import hmac
import logging
import math
import re
import secrets
from typing import Any

from homeassistant.const import EVENT_SERVICE_REGISTERED
from homeassistant.core import Event, HomeAssistant, callback
from homeassistant.helpers import device_registry as dr
from homeassistant.helpers import entity_registry as er
from homeassistant.helpers.storage import Store

from .controller_events import fired_inside

_LOGGER = logging.getLogger(__name__)

DATA = "smoker_display_events"
STORE_KEY = "smoker_display_secret"
EVENT = "esphome.smoker_display"
SET_SECRET_SUFFIX = "_set_display_secret"
BUTTONS = ("pause_program", "resume_program", "turn_the_grill_off", "turn_the_grill_on")
FOOD_SWITCHES = ("wrapped", "pulled")


def _slug(text: str) -> str:
    return re.sub(r"[^a-z0-9]+", "_", (text or "").lower()).strip("_")


def smoker_entity(hass: HomeAssistant, domain: str, key: str) -> str | None:
    """The smoker controller's entity for `key` (pit_target, pause_program, food_1_wrapped...), by its entity id or its
    name: never another device's."""
    from .watchdog import is_smoker_device

    devs, ents = dr.async_get(hass), er.async_get(hass)
    for ent in ents.entities.values():
        if ent.domain != domain or ent.disabled_by is not None or ent.platform != "esphome":
            continue
        if not (ent.entity_id.endswith("_" + key) or _slug(ent.original_name or "") == key):
            continue
        dev = devs.async_get(ent.device_id) if ent.device_id else None
        if dev is not None and is_smoker_device(dev):
            return ent.entity_id
    return None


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
    return None


class DisplayEvents:
    def __init__(self, hass: HomeAssistant) -> None:
        self.hass = hass
        self.store: Store = Store(hass, 1, STORE_KEY, private=True)
        self.secret = ""
        self.unsubs: list = []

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
            _LOGGER.debug("Ignored a smoker display event: not fired by a display that has the secret")
            return
        cmd = command(dict(event.data))
        if cmd is None:
            _LOGGER.debug("Ignored a smoker display event: not one of the display's commands")
            return
        domain, service, key, extra = cmd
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

    async def async_push_secret(self, service: str) -> None:
        try:
            await self.hass.services.async_call("esphome", service, {"secret": self.secret}, blocking=True)
        except Exception as err:  # noqa: BLE001 - the display may be offline; sent again when it reconnects
            _LOGGER.debug("Couldn't give the smoker display its secret: %s", err)

    def push_all(self) -> None:
        for service in self.hass.services.async_services().get("esphome", {}):
            if service.endswith(SET_SECRET_SUFFIX):
                self.hass.async_create_task(self.async_push_secret(service))

    @callback
    def _service_registered(self, event: Event) -> None:
        service = event.data.get("service") or ""
        if event.data.get("domain") == "esphome" and service.endswith(SET_SECRET_SUFFIX):
            self.hass.async_create_task(self.async_push_secret(service))


async def async_setup_display_events(hass: HomeAssistant) -> DisplayEvents:
    de = hass.data.get(DATA)
    if de is None:
        de = DisplayEvents(hass)
        await de.async_load()
        hass.data[DATA] = de
    async_unload_display_events(hass)
    de.unsubs = [hass.bus.async_listen(EVENT, de.async_handle),
                 hass.bus.async_listen(EVENT_SERVICE_REGISTERED, de._service_registered)]
    de.push_all()
    return de


def async_unload_display_events(hass: HomeAssistant) -> None:
    de = hass.data.get(DATA)
    if de:
        for unsub in de.unsubs:
            unsub()
        de.unsubs = []
