"""Hand a secret to this project's own ESPHome devices straight over their API connection.

Calling the device's action through Home Assistant's action registry (hass.services) would fire a call_service event
carrying the secret, and the recorder keeps every call_service event in the history database (and so in backups). So
the secret goes to the device's ESPHome connection directly, and only to devices that run this project's firmware
(their ESPHome project name), never to any ESPHome device that happens to declare an action with the same name.

When Home Assistant's ESPHome integration doesn't expose what this needs (a future change of its internals), nothing is
sent and a warning says so: the secret is never sent the old way instead.
"""

from __future__ import annotations

import inspect
import logging
import time
from collections.abc import Callable, Iterable
from typing import Any

from homeassistant.const import EVENT_STATE_CHANGED, STATE_UNAVAILABLE
from homeassistant.core import Event, HomeAssistant, callback
from homeassistant.helpers import device_registry as dr
from homeassistant.helpers import entity_registry as er

_LOGGER = logging.getLogger(__name__)

# The controller is the garage bridge or the smoker box (all-in-one or companion); paired units both answer.
CONTROLLER_PROJECT = ("legal-copy7045.gravity980-bridge", "legal-copy7045.smoker-onebox",
                      "legal-copy7045.smoker-onebox-companion")
DISPLAY_PROJECT = "legal-copy7045.smoker-display"
_warned: set[str] = set()


def model_of(project: str) -> str:
    """The device model Home Assistant's ESPHome integration gives a project (the part after the dot)."""
    return project.split(".", 1)[-1]


def _projects(project: str | tuple[str, ...]) -> tuple[str, ...]:
    return (project,) if isinstance(project, str) else tuple(project)


def pick_data(arg_names: Iterable[str], options: list[dict[str, Any]]) -> dict[str, Any] | None:
    """The first of `options` whose fields are exactly the action's arguments. (pure: tested)"""
    names = set(arg_names)
    return next((d for d in options if set(d) == names), None)


def _ours(hass: HomeAssistant, project: str | tuple[str, ...]):
    projects = _projects(project)
    found_any = False
    for entry in hass.config_entries.async_entries("esphome"):
        rd = getattr(entry, "runtime_data", None)
        info = getattr(rd, "device_info", None)
        if rd is None or info is None:
            continue
        found_any = True
        if getattr(info, "project_name", "") in projects and getattr(rd, "available", False):
            yield rd
    if not found_any and hass.config_entries.async_entries("esphome") and projects[0] not in _warned:
        _warned.add(projects[0])
        _LOGGER.warning("Can't reach the ESPHome devices' connections in this version of Home Assistant, so the "
                        "smoker's secret wasn't handed over (%s)", model_of(projects[0]))


async def async_run_action(hass: HomeAssistant, project: str | tuple[str, ...], action: str,
                           options: list[dict[str, Any]], first_only: bool = False) -> int:
    """Run `action` on every connected device of `project` with the first of `options` its arguments match
    (`first_only`: on one of them, for a command that paired units pass on to each other themselves).
    Returns how many devices it was sent to."""
    sent = 0
    for rd in list(_ours(hass, project)):
        svc = next((s for s in getattr(rd, "services", {}).values() if getattr(s, "name", None) == action), None)
        if svc is None:
            continue
        data = pick_data((a.name for a in getattr(svc, "args", [])), options)
        if data is None:
            continue
        try:
            res = rd.client.execute_service(svc, data)
            if inspect.isawaitable(res):
                await res
            sent += 1
            if first_only:
                break
        except Exception as err:  # noqa: BLE001 - the device may have just gone offline; sent again when it's back
            _LOGGER.debug("Couldn't run %s on %s: %s", action, getattr(info_of(rd), "project_name", "?"), err)
    return sent


def info_of(rd):
    return getattr(rd, "device_info", None)


@callback
def async_track_reconnect(hass: HomeAssistant, project: str | tuple[str, ...], action: Callable[[], None], gap_s: float = 10) -> Callable:
    """Call `action` when a device of `project` comes back (one of its entities leaves 'unavailable'), at most once
    every `gap_s` seconds. ESPHome registers a device's actions again only when they change, so an ordinary reconnect
    (or a device that lost what it was given) is seen here instead."""
    models = {model_of(p) for p in _projects(project)}
    last = [-1e9]
    cache: dict[str, bool] = {}

    def is_ours(entity_id: str) -> bool:
        if entity_id not in cache:
            ent = er.async_get(hass).async_get(entity_id)
            dev = dr.async_get(hass).async_get(ent.device_id) if ent and ent.device_id else None
            cache[entity_id] = bool(ent and ent.platform == "esphome" and dev and (dev.model or "").lower() in models)
        return cache[entity_id]

    @callback
    def back(event: Event) -> None:
        old, new = event.data.get("old_state"), event.data.get("new_state")
        if old is None or new is None or old.state != STATE_UNAVAILABLE or new.state == STATE_UNAVAILABLE:
            return
        if not is_ours(event.data.get("entity_id", "")):
            return
        now = time.monotonic()
        if now - last[0] < gap_s:
            return
        last[0] = now
        action()

    return hass.bus.async_listen(EVENT_STATE_CHANGED, back)
