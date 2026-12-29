""""Point the controller at the test grill" (test_grill.py): records each smoker unit's Grill IP address and sets it
to Home Assistant's; put back when the test grill stops. Admin only."""

from __future__ import annotations

from homeassistant.components.button import ButtonEntity
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .test_grill import BUTTON_ID, DATA, TestGrill, require_admin


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry, add: AddEntitiesCallback) -> None:
    add([TestGrillPointButton(hass.data[DATA])])


class TestGrillPointButton(ButtonEntity):
    _attr_has_entity_name = False
    _attr_name = "Smoker point the controller at the test grill"
    _attr_unique_id = "smoker_test_grill_point"
    _attr_icon = "mdi:ip-network-outline"
    _attr_should_poll = False

    def __init__(self, tg: TestGrill) -> None:
        self.tg = tg
        self.entity_id = BUTTON_ID

    @property
    def available(self) -> bool:
        return self.tg.running

    async def async_added_to_hass(self) -> None:
        self.tg.listeners.append(self.async_write_ha_state)

    async def async_will_remove_from_hass(self) -> None:
        if self.async_write_ha_state in self.tg.listeners:
            self.tg.listeners.remove(self.async_write_ha_state)

    async def async_press(self) -> None:
        await require_admin(self.hass, self._context)
        await self.tg.point()
