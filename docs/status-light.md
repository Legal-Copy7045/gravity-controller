# The bridge's status light

The ESP32-S3-DevKitC-1 has a small RGB light (a WS2812) next to its USB sockets. From 1.16.0 the bridge firmware
uses it to show how the controller is doing, so a glance at the box tells you whether to open your phone.
(The Smoker Box, the Smoker Companion and the smoker display have a screen instead: they don't have this light.)

| The light | What it means | What to do |
|---|---|---|
| **Red, flashing** (twice a second) | An alarm: the fire may be out, the pit is running away, a food is done or due to come off, a probe reading jumped, the grill lost its connection mid-cook, or the grill itself is alarming | Look at your phone or the device page. It stays red for 10 minutes after the alert (or while the grill alarms), or until a newer alert that isn't an alarm. |
| **Purple, pulsing** | Another unit asks to pair and waits for **Allow** on this one, or a firmware update is installing | Allow (or refuse) on the device page; during an update, leave the power on. |
| **Amber** | Not on the Wi-Fi | Check the router, or the Wi-Fi settings (the setup hotspot after a restart). The grill link over Bluetooth can carry on. |
| **Blue** | On the Wi-Fi, but the grill isn't connected | Normal while the grill is off. Otherwise check the grill is in range, or **Bridge enabled**. |
| **Green, breathing slowly** | The grill is connected, all fine | Nothing. |
| Off | Turned off, or the night window | |

When more than one applies, the first one in the table wins.

## Settings

On the device page, **Setup › Maintenance** (Advanced), and as entities in Home Assistant (the controller's device):

- **Status light**: on or off (on to start with). Off is off: alarms don't show either.
- **Status light brightness**: 5-100 %, 15 % to start with, so it doesn't light up the garage. An alarm flashes at
  double the setting (up to full).
- **Status light off at night**, with **Status light night from** and **until** (hours, 22 to 7 to start with, in
  the controller's time zone: Setup › Your time zone, or Home Assistant's). Alarms still show at night. The same hour
  twice means no night window.
- **Status light pin**: which pin the light is on. Most DevKitC-1 boards have it on **GPIO48**; the v1.1 boards on
  **GPIO38**. If the light stays dark, pick the other one: nothing else needs changing (both pins are free on this
  board, and the one not chosen is kept dark).
- **Status light shows** (diagnostic): what it shows now, in words ("blue: grill not connected").

They are kept through restarts and updates, and changing them needs the page's PIN like any other setting. A paired
unit doesn't copy them: each board keeps its own.

## How it works

`firmware/status-light.yaml` (included by `firmware/gravity980-bridge.yaml` only) drives the light from the main loop
every 100 ms with ESPHome's `esp32_rmt_led_strip` light (WS2812, one LED, GRB), and writes it only when the colour
changes. What it shows is worked out by `firmware/status_light.h`, a small function with no ESPHome in it that
`make -C tests` checks (`tests/test_status_light.cpp`). It never waits on the grill link, the network or anything
else. The alarm comes from the controller's own alerts (the **Last alert** entity) and the grill's **Grill alarm**;
the unit that isn't in charge of the cook (a paired unit following the other one) sends no alerts, so it doesn't
flash red for them.
