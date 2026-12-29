"""The Smoker test grill's switch (test_grill.py): on runs the simulated grill, off stops it and puts the controller's
Grill IP address back. Admin only; never on after a start of Home Assistant (no restored state)."""

from __future__ import annotations

from typing import Any

from homeassistant.components.switch import SwitchEntity
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .test_grill import DATA, SWITCH_ID, TestGrill, require_admin

# Everything but the on/off state changes every few seconds while it runs: kept out of the recorder.
UNRECORDED = frozenset({
    "minutes", "port", "pointed", "test_cooks", "scenarios", "speeds", "address", "speed", "scenario", "client", "ends",
    "commands", "pit_f", "pit_target_f", "food1_f", "food1_target_f", "food2_f", "food2_target_f", "on", "turbo",
    "lid_open", "silent", "idle", "pit_held", "fuel_out", "fire_out", "sim_minutes", "food1_stalling",
})


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry, add: AddEntitiesCallback) -> None:
    add([TestGrillSwitch(hass.data[DATA])])


class TestGrillSwitch(SwitchEntity):
    _attr_has_entity_name = False
    _attr_name = "Smoker test grill"
    _attr_unique_id = "smoker_test_grill"
    _attr_icon = "mdi:grill-outline"
    _attr_should_poll = False
    _unrecorded_attributes = UNRECORDED

    def __init__(self, tg: TestGrill) -> None:
        self.tg = tg
        self.entity_id = SWITCH_ID

    async def async_added_to_hass(self) -> None:
        self.tg.listeners.append(self.async_write_ha_state)

    async def async_will_remove_from_hass(self) -> None:
        if self.async_write_ha_state in self.tg.listeners:
            self.tg.listeners.remove(self.async_write_ha_state)

    @property
    def is_on(self) -> bool:
        return self.tg.running

    @property
    def extra_state_attributes(self) -> dict[str, Any]:
        return self.tg.attrs()

    async def async_turn_on(self, **kwargs: Any) -> None:
        await require_admin(self.hass, self._context)
        await self.tg.start()

    async def async_turn_off(self, **kwargs: Any) -> None:
        await require_admin(self.hass, self._context)
        await self.tg.stop()
