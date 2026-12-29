"""Smoker: a live sidebar dashboard for the Gravity 980 smoker controller.

The controller itself is an ESPHome device (see the repository's firmware/);
this integration adds the dashboard page and the cook journal (with photo identification of what's being cooked). Automations, notifications and
the AI advisor live in the package (package/smoker.yaml, a copy of homeassistant/packages/smoker.yaml), which the
action smoker.install_package writes into /config/packages.
"""

from __future__ import annotations

from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant

import json
from pathlib import Path

from .controller_events import async_setup_controller_events, async_unload_controller_events
from .display_events import async_setup_display_events, async_unload_display_events
from .device_pin import async_setup_device_pin, async_unload_device_pin
from .journal import async_setup_journal, async_unload_journal
from .sharing import async_setup_sharing, async_unload_sharing
from .package_install import async_setup_package_install
from .panel import async_remove_panel, async_setup_panel
from .test_grill import async_setup_test_grill, async_unload_test_grill
from .watchdog import async_setup_watchdog, async_unload_watchdog

DOMAIN = "smoker"
PLATFORMS = ["switch", "button"]  # the test grill's switch and its "point the controller" button (test_grill.py)


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    # Checks the controller's esphome.smoker_* events and passes the genuine ones on as smoker_controller_* (the
    # journal and the package listen to those).
    await async_setup_controller_events(hass)
    # The smoker display's controls (esphome.smoker_display events, signed with the display secret).
    await async_setup_display_events(hass)
    journal = await async_setup_journal(hass)
    await async_setup_panel(hass)
    version = await hass.async_add_executor_job(
        lambda: json.loads((Path(__file__).parent / "manifest.json").read_text())["version"])
    await async_setup_sharing(hass, journal, version)
    await async_setup_package_install(hass, version)
    await async_setup_watchdog(hass)
    # Set or clear the controller's device page PIN from Home Assistant (admin).
    await async_setup_device_pin(hass)
    # The test grill (off until switched on; docs/test-grill.md).
    await async_setup_test_grill(hass)
    await hass.config_entries.async_forward_entry_setups(entry, PLATFORMS)
    return True


async def async_unload_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    if not await hass.config_entries.async_unload_platforms(entry, PLATFORMS):
        return False
    await async_unload_test_grill(hass)  # stopped, the controller's Grill IP address put back
    async_unload_controller_events(hass)
    async_unload_display_events(hass)
    async_unload_journal(hass)
    async_unload_sharing(hass)
    async_remove_panel(hass)
    async_unload_watchdog(hass)
    async_unload_device_pin(hass)
    # Removed or disabled: its action and the states it published go too.
    hass.services.async_remove(DOMAIN, "install_package")
    for eid in ("sensor.smoker_journal", "sensor.smoker_community"):
        hass.states.async_remove(eid)
    return True
