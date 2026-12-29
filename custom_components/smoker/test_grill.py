"""Test grill: a simulated Gravity 980 inside Home Assistant, to try the controller, the smoker box and Home Assistant
without the real grill (docs/test-grill.md).

* The "Smoker test grill" switch (switch.smoker_test_grill) runs a simulated stock controller (grill_model.py, the
  same model as tools/fake_grill.py) as a TCP server on Home Assistant's own home-network address, port 3333: a 16-byte
  status frame every second, the 4-byte `FF <id> <hi> <lo>` commands. Off by default, never on after a start of Home
  Assistant, and it turns itself off after a set time (3 hours unless chosen otherwise).
* "Point the controller at the test grill" (button.smoker_test_grill_point) records each smoker unit's "Grill IP
  address" and sets it to Home Assistant's address. When the test grill stops (switched off, its time is up, Home
  Assistant stops, the integration is removed) the recorded addresses are put back. They're saved, so a restart in the
  middle of a test still puts them back (once the controller is connected again), and an address someone changed in
  the meantime is left alone.
* While it runs (and for 15 minutes after), cook summaries are test cooks: kept on the test grill, never in the
  journal, never shared. The package's notifications start with "TEST:" (homeassistant/packages/smoker.yaml).
* Security (docs/security.md): it listens only while on, only on Home Assistant's home-network address, talks to one
  controller at a time from a private address, speaks only the 980's protocol (anything else closes the connection),
  never connects anywhere itself (so it can't send anything to the real grill), and every control is admin-only (the
  smoker.test_grill action, and the switch and button refuse a non-admin user).
"""

from __future__ import annotations

import asyncio
import collections
import ipaddress
import logging
import math
import re
import time
from typing import Any

import voluptuous as vol

from homeassistant.const import EVENT_HOMEASSISTANT_STOP
from homeassistant.core import Context, Event, HomeAssistant, ServiceCall, callback
from homeassistant.exceptions import HomeAssistantError, ServiceValidationError, Unauthorized
from homeassistant.helpers import config_validation as cv
from homeassistant.helpers.event import async_call_later, async_track_state_change_event
from homeassistant.helpers.service import async_register_admin_service
from homeassistant.helpers.storage import Store

from . import grill_model

_LOGGER = logging.getLogger(__name__)

DOMAIN = "smoker"
DATA = "smoker_test_grill"
SERVICE = "test_grill"
PORT = 3333  # the 980's own port: the controller always connects to it
SWITCH_ID = "switch.smoker_test_grill"
BUTTON_ID = "button.smoker_test_grill_point"
STORE_KEY = "smoker_test_grill"
DEFAULT_MINUTES = 180
MAX_MINUTES = 720
SPEEDS = (1, 10, 30, 60, 120)
TEST_AFTER_S = 900  # a cook summary this soon after the test grill stopped is still a test cook
TICK_S = 0.5        # the model's step
PUBLISH_S = 5       # the switch's readings (not recorded: _unrecorded_attributes)
MAX_COMMANDS = 20   # the last commands received, for the card
NOTE_ID = "smoker_test_grill_restore"
IP_TEXT = "grill_ip_address"

ACTIONS = ("start", "stop", "point", "set", "scenario", "reset")
SCHEMA = vol.Schema({
    vol.Required("action"): vol.In(ACTIONS),
    vol.Optional("minutes"): vol.All(vol.Coerce(int), vol.Range(min=5, max=MAX_MINUTES)),
    vol.Optional("point"): cv.boolean,
    vol.Optional("speed"): vol.All(vol.Coerce(int), vol.In(SPEEDS)),
    vol.Optional("scenario"): vol.In(tuple(grill_model.SCENARIOS)),
    # Overrides: a number holds/sets it, null lets the model run again (pit) or unplugs the probe (food).
    vol.Optional("pit_f"): vol.Any(None, vol.All(vol.Coerce(float), vol.Range(min=0, max=900))),
    vol.Optional("food1_f"): vol.Any(None, vol.All(vol.Coerce(float), vol.Range(min=0, max=400))),
    vol.Optional("food2_f"): vol.Any(None, vol.All(vol.Coerce(float), vol.Range(min=0, max=400))),
    vol.Optional("lid_open"): cv.boolean,
    vol.Optional("fuel_out"): cv.boolean,
    vol.Optional("fire_out"): cv.boolean,
    vol.Optional("silent"): cv.boolean,
    vol.Optional("idle"): cv.boolean,
    vol.Optional("drop"): cv.boolean,
    vol.Optional("on"): cv.boolean,
})


def _private(ip: str) -> bool:
    try:
        a = ipaddress.ip_address(ip.split("%")[0])
    except ValueError:
        return False
    if isinstance(a, ipaddress.IPv6Address) and a.ipv4_mapped:
        a = a.ipv4_mapped
    return a.is_private and not a.is_loopback and not a.is_link_local and not a.is_unspecified


def lan_ok(ip: str) -> bool:
    """An address the test grill may listen on, and a client it talks to: private (home network) only."""
    return _private(ip)


async def require_admin(hass: HomeAssistant, context: Context | None) -> None:
    """The switch and the button: refuse a user who isn't an admin (an automation's or Home Assistant's own call has no
    user)."""
    uid = context.user_id if context else None
    if uid is None:
        return
    user = await hass.auth.async_get_user(uid)
    if user is None or not user.is_admin:
        raise Unauthorized(context=context, permission="admin")


def controller_ip_texts(hass: HomeAssistant) -> list[str]:
    """Every connected smoker unit's "Grill IP address" text (never another device's)."""
    from homeassistant.helpers import device_registry as dr, entity_registry as er

    from .watchdog import is_smoker_device

    devs, out = dr.async_get(hass), []
    for ent in er.async_get(hass).entities.values():
        if ent.domain != "text" or ent.platform != "esphome" or ent.disabled_by is not None:
            continue
        name = re.sub(r"[^a-z0-9]+", "_", (ent.original_name or "").lower()).strip("_")
        if not (ent.entity_id.endswith("_" + IP_TEXT) or name == IP_TEXT):
            continue
        dev = devs.async_get(ent.device_id) if ent.device_id else None
        st = hass.states.get(ent.entity_id)
        # (The Smoker Companion ignores its Grill IP address: it reads the grill through its paired controller, so it
        # follows the test grill when the controller does.)
        companion = dev is not None and "companion" in (dev.model or "").lower()
        if dev is not None and is_smoker_device(dev) and not companion and st is not None and st.state != "unavailable":
            out.append(ent.entity_id)
    return sorted(out)


def _controller_hosts(hass: HomeAssistant) -> list[str]:
    """The smoker units' addresses as Home Assistant's ESPHome entries know them (to pick the right network)."""
    from homeassistant.helpers import device_registry as dr

    from .watchdog import is_smoker_device

    devs, hosts = dr.async_get(hass), []
    for entry in hass.config_entries.async_entries("esphome"):
        if any(is_smoker_device(d) for d in dr.async_entries_for_config_entry(devs, entry.entry_id)):
            h = str(entry.data.get("host") or "")
            if h:
                hosts.append(h)
    return hosts


async def lan_address(hass: HomeAssistant) -> str:
    """Home Assistant's own address on the home network: the one it reaches the controller from, else its default."""
    from homeassistant.components import network

    for h in _controller_hosts(hass):
        try:
            ipaddress.ip_address(h)
        except ValueError:
            continue
        try:
            ip = await network.async_get_source_ip(hass, target_ip=h)
        except Exception:  # noqa: BLE001 - try the next way
            continue
        if ip and lan_ok(ip):
            return ip
    try:
        ip = await network.async_get_source_ip(hass)
    except Exception:  # noqa: BLE001
        ip = None
    if ip and lan_ok(ip):
        return ip
    from homeassistant.helpers.network import NoURLAvailableError, get_url
    from yarl import URL

    try:
        host = URL(get_url(hass, allow_internal=True, allow_external=False, allow_cloud=False, allow_ip=True)).host or ""
    except NoURLAvailableError:
        host = ""
    if lan_ok(host):
        return host
    raise HomeAssistantError("Home Assistant doesn't know its address on the home network (Settings > System > "
                             "Network), so the test grill has nowhere to listen")


class TestGrill:
    def __init__(self, hass: HomeAssistant) -> None:
        self.hass = hass
        self.store: Store = Store(hass, 1, STORE_KEY)
        self.data: dict[str, Any] = {"minutes": DEFAULT_MINUTES, "restore": {}, "host": None}
        self.model: grill_model.Grill | None = None
        self.server: asyncio.base_events.Server | None = None
        self.host: str | None = None
        self.speed = 1
        self.scenario: str | None = None
        self.started = self.ends = None
        self.stopped_at: float | None = None
        self.writer: asyncio.StreamWriter | None = None
        self.client: str | None = None
        self.commands: collections.deque = collections.deque(maxlen=MAX_COMMANDS)
        self.test_cooks: list[dict] = []
        self.listeners: list = []  # the switch and the button: called when something changed
        self._tick_task: asyncio.Task | None = None
        self._off = None
        self._watch = None
        self._stop_unsub = None
        self._last_pub = 0.0
        self._lock = asyncio.Lock()

    @property
    def running(self) -> bool:
        return self.server is not None

    # ---- saved settings and the addresses to put back
    async def async_load(self) -> None:
        stored = await self.store.async_load()
        if isinstance(stored, dict):
            self.data.update({k: stored[k] for k in ("minutes", "restore", "host") if k in stored})
        if not isinstance(self.data.get("restore"), dict):
            self.data["restore"] = {}
        self._stop_unsub = self.hass.bus.async_listen_once(EVENT_HOMEASSISTANT_STOP, self._ha_stopping)
        if self.data["restore"]:
            # Home Assistant restarted in the middle of a test: the controller still points here. Put it back as soon
            # as it's connected again (it may take a minute after a start).
            self.hass.async_create_task(self.restore_addresses())

    async def _save(self) -> None:
        await self.store.async_save(self.data)

    # ---- start / stop
    async def start(self, minutes: int | None = None) -> None:
        async with self._lock:
            if minutes:
                self.data["minutes"] = int(minutes)
            mins = int(self.data.get("minutes") or DEFAULT_MINUTES)
            if not self.running:
                host = await lan_address(self.hass)
                self.model = grill_model.Grill(log=None)
                try:
                    self.server = await asyncio.start_server(self._client, host, PORT, reuse_address=True,
                                                             limit=1024)
                except OSError as err:
                    self.model = None
                    raise HomeAssistantError(f"The test grill can't listen on {host}:{PORT}: {err.strerror or err}") from err
                self.host, self.speed, self.scenario = host, 1, None
                self.started = time.time()
                self.commands.clear()
                self._tick_task = self.hass.async_create_background_task(self._tick(), "smoker test grill")
                _LOGGER.warning("Test grill on, listening on %s:%d for %d min", host, PORT, mins)
            # (on already: the time starts again)
            if self._off:
                self._off()
            self.ends = time.time() + mins * 60
            self._off = async_call_later(self.hass, mins * 60, self._time_up)
            await self._save()
        self._changed(True)

    @callback
    def _time_up(self, _now=None) -> None:
        self._off = None
        self.hass.async_create_task(self.stop("its time was up"))

    async def _ha_stopping(self, _event: Event) -> None:
        self._stop_unsub = None
        await self.stop("Home Assistant is stopping")

    async def stop(self, why: str = "switched off") -> None:
        async with self._lock:
            was = self.running
            if self._off:
                self._off()
                self._off = None
            if self._tick_task:
                self._tick_task.cancel()
                self._tick_task = None
            self._close_client()
            if self.server is not None:
                self.server.close()
                self.server = None
            if was:
                self.stopped_at = time.time()
                _LOGGER.warning("Test grill off (%s)", why)
            self.ends = None
        await self.restore_addresses()
        self._changed(True)

    # ---- the controller's Grill IP address
    async def point(self) -> list[str]:
        if not self.running or not self.host:
            raise ServiceValidationError("Turn the test grill on first")
        texts = controller_ip_texts(self.hass)
        if not texts:
            raise HomeAssistantError("No connected smoker controller with a \"Grill IP address\" found")
        rec = self.data["restore"]
        for eid in texts:
            cur = self.hass.states.get(eid).state
            if cur in ("unknown",):
                cur = ""
            if cur != self.host and eid not in rec:
                rec[eid] = cur  # what to put back ("" = the grill's own reported address)
        self.data["host"] = self.host
        await self._save()  # saved before the change: a restart from here on still puts it back
        for eid in texts:
            await self.hass.services.async_call("text", "set_value", {"entity_id": eid, "value": self.host},
                                                blocking=True)
        _LOGGER.warning("Pointed %s at the test grill (%s)", ", ".join(texts), self.host)
        self._changed(True)
        return texts

    async def restore_addresses(self) -> None:
        rec: dict = self.data.get("restore") or {}
        if not rec:
            return
        ours, left = self.data.get("host"), {}
        for eid, old in rec.items():
            st = self.hass.states.get(eid)
            if st is None or st.state in ("unavailable", "unknown"):
                left[eid] = old  # not connected (yet): later
                continue
            if ours and st.state != ours:
                _LOGGER.info("%s was changed during the test (now %s): left as it is", eid, st.state)
                continue
            try:
                await self.hass.services.async_call("text", "set_value", {"entity_id": eid, "value": old},
                                                    blocking=True)
                _LOGGER.warning("Put %s back to %s after the test", eid, old or "(empty: the grill's own address)")
            except Exception as err:  # noqa: BLE001 - tried again when it comes back
                _LOGGER.warning("Couldn't put %s back yet: %s", eid, err)
                left[eid] = old
        self.data["restore"] = left
        if not left:
            self.data["host"] = None
        await self._save()
        self._watch_pending()

    @callback
    def _watch_pending(self) -> None:
        from homeassistant.components import persistent_notification

        if self._watch:
            self._watch()
            self._watch = None
        left = list(self.data.get("restore") or {})
        if not left:
            persistent_notification.async_dismiss(self.hass, NOTE_ID)
            return
        persistent_notification.async_create(
            self.hass, "The smoker controller still points at the test grill (its Grill IP address is Home "
            "Assistant's). It's put back as soon as the controller is connected again.", "Smoker test grill", NOTE_ID)

        @callback
        def came_back(event: Event) -> None:
            new = event.data.get("new_state")
            if new is not None and new.state not in ("unavailable", "unknown") and not self.running:
                self.hass.async_create_task(self.restore_addresses())

        self._watch = async_track_state_change_event(self.hass, left, came_back)

    # ---- the simulation and the connection
    async def _tick(self) -> None:
        last = next_frame = time.monotonic()
        try:
            while True:
                await asyncio.sleep(TICK_S)
                now = time.monotonic()
                m = self.model
                if m is None:
                    return
                m.step((now - last) * self.speed / 3600)
                last = now
                if m.drop:
                    m.drop = False
                    self._close_client()
                if now >= next_frame:
                    next_frame = now + 1.0
                    w = self.writer
                    if w is not None and not m.silent:
                        try:
                            w.write(m.frame())
                        except (ConnectionError, RuntimeError):
                            self._close_client()
                if now - self._last_pub >= PUBLISH_S:
                    self._changed()
        except asyncio.CancelledError:
            pass

    async def _client(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        peer = writer.get_extra_info("peername") or ("", 0)
        ip = str(peer[0])
        if not lan_ok(ip):  # (only the home network)
            writer.close()
            return
        if self.writer is not None:
            self._close_client()  # one controller at a time: the newest (a reconnect) wins
        self.writer, self.client = writer, ip
        self._changed(True)
        try:
            while self.writer is writer:
                data = await reader.readexactly(4)
                if data[0] != 0xFF:
                    _LOGGER.warning("Test grill: %s sent something that isn't the 980's protocol: closed", ip)
                    break
                if self.model is None:
                    break
                said = self.model.command(data)
                self.commands.appendleft({"at": time.time(), "hex": data.hex(" "), "what": said})
                self._changed(True)
        except (asyncio.IncompleteReadError, ConnectionError, asyncio.CancelledError):
            pass
        finally:
            if self.writer is writer:
                self._close_client()
            else:
                writer.close()

    @callback
    def _close_client(self) -> None:
        w, self.writer, self.client = self.writer, None, None
        if w is not None:
            w.close()
            self._changed(True)

    # ---- controls
    async def set(self, d: dict) -> None:
        if not self.running or self.model is None:
            raise ServiceValidationError("Turn the test grill on first")
        if "speed" in d:
            self.speed = int(d["speed"])
        changes = {k: d[k] for k in ("pit_f", "food1_f", "food2_f", "fuel_out", "fire_out", "silent", "idle", "on")
                   if k in d}
        if "lid_open" in d:
            changes["door"] = d["lid_open"]
        if d.get("drop"):
            changes["drop"] = True
        self.model.apply(changes)
        self._changed(True)

    async def load(self, name: str) -> None:
        if not self.running or self.model is None:
            raise ServiceValidationError("Turn the test grill on first")
        sc = grill_model.load_scenario(self.model, name)
        self.speed, self.scenario = sc["speed"], name
        self._changed(True)

    async def reset(self) -> None:
        if not self.running or self.model is None:
            raise ServiceValidationError("Turn the test grill on first")
        self.model.reset()
        self.speed, self.scenario = 1, None
        self._changed(True)

    # ---- test cooks
    def is_test_time(self) -> bool:
        return self.running or (self.stopped_at is not None and time.time() - self.stopped_at < TEST_AFTER_S)

    @callback
    def note_test_cook(self, summary: dict) -> None:
        keep: dict[str, Any] = {}
        for k in ("profile", "name", "total_h", "pit_c", "stall_h", "target_c"):  # (from a device: checked)
            v = summary.get(k)
            if isinstance(v, str):
                keep[k] = v[:40]
            elif isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) and abs(v) < 10000:
                keep[k] = round(float(v), 2)
        keep["ended"] = time.time()
        keep["test"] = True
        self.test_cooks = (self.test_cooks + [keep])[-5:]
        self._changed(True)

    # ---- what the switch shows
    def attrs(self) -> dict:
        a: dict[str, Any] = {"minutes": self.data.get("minutes"), "port": PORT,
                             "pointed": sorted(self.data.get("restore") or {}),
                             "test_cooks": self.test_cooks, "scenarios": {k: v["title"] for k, v in grill_model.SCENARIOS.items()},
                             "speeds": list(SPEEDS)}
        if self.running and self.model is not None:
            a.update(self.model.snapshot())
            a.update({"address": self.host, "speed": self.speed, "scenario": self.scenario, "client": self.client,
                      "ends": self.ends, "commands": list(self.commands)[:8]})
        return a

    @callback
    def _changed(self, now: bool = False) -> None:
        self._last_pub = time.monotonic()
        for cb in list(self.listeners):
            cb()

    async def unload(self) -> None:
        await self.stop("the integration was unloaded")
        if self._watch:
            self._watch()
            self._watch = None
        if self._stop_unsub:
            self._stop_unsub()
            self._stop_unsub = None


def is_test_cook(hass: HomeAssistant) -> TestGrill | None:
    """The test grill when a cook summary arriving now is a test cook (it's on, or stopped in the last 15 min)."""
    tg = hass.data.get(DATA)
    return tg if tg is not None and tg.is_test_time() else None


async def async_setup_test_grill(hass: HomeAssistant) -> TestGrill:
    tg = hass.data.get(DATA)
    if tg is None:
        tg = hass.data[DATA] = TestGrill(hass)
        await tg.async_load()
    elif tg._stop_unsub is None:
        tg._stop_unsub = hass.bus.async_listen_once(EVENT_HOMEASSISTANT_STOP, tg._ha_stopping)

    async def handle(call: ServiceCall) -> None:
        d, a = call.data, call.data["action"]
        if a == "start":
            await tg.start(d.get("minutes"))
            if d.get("point"):
                await tg.point()
            if "scenario" in d:
                await tg.load(d["scenario"])
            rest = {k: v for k, v in d.items() if k not in ("action", "minutes", "point", "scenario")}
            if rest:
                await tg.set(rest)
        elif a == "stop":
            await tg.stop()
        elif a == "point":
            await tg.point()
        elif a == "scenario":
            if "scenario" not in d:
                raise ServiceValidationError("Which scenario? " + ", ".join(grill_model.SCENARIOS))
            await tg.load(d["scenario"])
            if "speed" in d:
                await tg.set({"speed": d["speed"]})
        elif a == "reset":
            await tg.reset()
        else:
            await tg.set({k: v for k, v in d.items() if k != "action"})

    async_register_admin_service(hass, DOMAIN, SERVICE, handle, SCHEMA)
    return tg


async def async_unload_test_grill(hass: HomeAssistant) -> None:
    hass.services.async_remove(DOMAIN, SERVICE)
    tg = hass.data.pop(DATA, None)
    if tg is not None:
        await tg.unload()
