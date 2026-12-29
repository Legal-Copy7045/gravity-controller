# Smoker display

An optional 3.5" touch screen that shows what the smoker is doing and has its main controls. Put it in the kitchen
or on the patio. It works through Home Assistant: it reads the smoker's entities there, and its buttons send events
that the Smoker integration checks and carries out. It never talks to the controller directly, so it adds nothing to the controller's network exposure.

## Hardware

**Guition JC3248W535** (sold as "JC3248W535C", "-I-Y" with a case): ESP32-S3 with 16 MB flash and 8 MB PSRAM, a 320x480
IPS panel (AXS15231B, QSPI) with capacitive touch, USB-C. The display runs it in landscape (480x320). Other boards
need their own YAML (display, touch and backlight pins).

Pins used: display QSPI CS 45, CLK 47, D0-D3 21/48/40/39; backlight GPIO 1 (PWM); touch I2C SDA 4, SCL 8, INT 3;
BOOT button GPIO 0; speaker (header P6, the board's own amplifier) I2S DIN 41, BCLK 42, LRCLK 2. The SD card slot
and battery connector aren't used.

**Speaker (optional, from 1.9.0):** the alarm needs a small speaker on the 2-pin P6 header (8 Ω, 1-3 W, such as a 28 or
40 mm "JST 1.25" speaker; some boards come with one). Without it the display still wakes and shows the alert.

## Install

1. Open the [web installer](https://smoker.suspicious-goose.com/) in Chrome or Edge on a computer, plug
   the display in with a USB-C data cable and click **Install the smoker display**. Enter your Wi-Fi when asked
   (2.4 GHz). Not asked? Within 15 minutes of it starting, join the **Smoker display setup** hotspot from your phone
   (it appears after 90 s without Wi-Fi), or press the BOOT button on the back and use Bluetooth (Improv).
2. In Home Assistant, add the discovered **Smoker display** (within 15 minutes of it starting). Leave **Allow the
   device to perform Home Assistant actions** off, as for the controller: the buttons don't need it.
3. Update the Smoker integration to 1.8.0 or later (it carries out the display's buttons). The integration hands the
   display a secret when it connects; until then the screen shows everything but its buttons do nothing.
4. Restart the controller once after updating it to 1.8.0, so Home Assistant has its new **Last alert** entity.
5. For the alarm to clear the phone's copy of an alert, and for "I topped it up" on the display, use the Smoker
   integration, the package and the controller at 1.9.0 or later.

Updates come over the air like the controller's: an update appears on the display's device in Home Assistant. They're
signed with the project's key, and the display refuses anything else (see [security](security.md)).

### Your own entity names

The display looks for the controller's default entity ids (`sensor.smoker_pit_temperature`, `number.smoker_pit_target`,
`sensor.smoker_food_1_temperature` and so on). If your controller's entities start with something other than `smoker_`,
or you use °C or a 24-hour clock, build the display yourself: copy the `firmware/display` folder, change the
substitutions at the top of `smoker-display.yaml` and compile it with ESPHome 2026.11 or newer:

```yaml
substitutions:
  smoker: smoker            # the controller's entity id prefix
  temperature_unit: "F"     # or "C"
  clock_24h: "false"        # "true" for 14:47
```

A build of your own needs a signing key of your own (`espsecure generate-signing-key --version 2 --scheme rsa3072
signing_key.pem` next to the YAML), and from then on takes only updates signed with it.

## The screens

The display picks the screen that fits: the cook while the grill is on, a cook is active or a program is running;
"Grill off" otherwise; an alert as soon as the controller sends one; the last readings when the connection drops. A
screen you opened (a food, the pit history, settings) goes back to the cook after 3 minutes without a touch.

- **Cooking:** the grill's link and how long the cook has run, and the **Settings** button (the gear, top right);
  the pit temperature and how it's doing against the target; the target with **-** and **+** (5 °F or 2 °C a tap,
  sent to Home Assistant at once); up to three foods in use (temperature, target, stall or rate, estimated finish; "No
  probe reading" for a named food without one); the program's step and **Pause**/**Resume**; the power button. With
  no food in use the right half says so, with **Pit history** and **Settings** buttons.
- **Tap the pit:** the pit temperature as a graph against the target (dashed) for the last hour, three hours or the
  whole cook, with the average, low and high and the share of time within 10 °F (5 °C) of the target. The display
  records this itself, a reading every 30 seconds for up to 24 hours: it starts afresh when the display restarts.
- **Tap a food:** its temperature, the stage it's in, where to pull it, the estimated finish and range, how fast it's
  rising, and **Wrapped it** / **Pulled it** (tap again to undo).
- **Glance:** during a cook, after a minute without a touch: the pit in big digits, the target, the first two foods
  with their estimated finish, the kitchen timer and rest countdowns and the charcoal level, readable from across the
  patio. A tap brings back the cooking screen.
- **Alert:** the controller's newest alert (fire out, pit off target, food done, charcoal, lid...), red when urgent.
  The screen wakes and, with a speaker, rings: once (and again a minute later) for an alert worth a look, every 15
  seconds for up to 10 minutes for an urgent one. **Got it** (or **Show the cook**) stops it, clears it and clears the same alert on your
  phone (Home Assistant's companion app; alerts the controller sends straight to ntfy, Pushover or Telegram stay). A
  low-charcoal alert offers **I topped it up (full)** in place of Show the cook, which sets the charcoal level to full. The end of the rest timer
  shows here too (never over an urgent alert). An alert already there when the display starts isn't shown again.
- **Timers:** the controller's kitchen timer and the package's rest timer count down in the cooking screen's header
  (and on the glance and Grill off screens).
- **Turning the grill off:** the controller turns the grill off only on a second press within 10 seconds. The power
  button is the first press; this screen's **Turn off** is the second. **Keep it on**, or waiting, does nothing.
- **Grill off:** the pit reading, the program loaded, the charcoal level with **Topped up** (tap twice: the hopper is
  full again), **Turn the grill on** (tap twice, the same way) and **Settings** (also on the cooking screen): brightness
  by day and from 10 PM to 6 AM, the alarm sound on or off, version and address. Its back arrow returns to the screen
  that fits. The pit history's **Charcoal** box has the same Topped up.
- **Brightness:** full while you use it or an alert is up, a quarter after a minute without a touch, off after 5
  minutes when nothing is cooking. A touch on the dark screen only wakes it (it doesn't press what's under your
  finger). The display sets its own backlight, so the **Screen** light in Home Assistant is overridden at the next
  change.
- **No connection:** when Home Assistant, or the controller, goes away: the last readings and when they were taken.
  The controls come back with the connection.
- **On the Smoker Box and the Smoker Companion** (the same screens, reading the controller on the board): the header
  says "Grill through the garage controller" when the grill is read through the paired unit (shortened to "Grill via
  controller" next to a timer). The Companion says what's true when there is no grill: "Not paired with the garage
  controller" (the Grill off screen then reads "Not paired yet" and says where to pair it), "Can't reach the garage
  controller", or "Grill not connected to the garage controller"; an unpaired Companion always shows that screen, even
  with a cook or a paused program kept from before. Its Settings screen shows "Garage controller: paired" or "not
  paired" and the paired unit's status line.

The mock-ups the screens were built from are in the project's design notes (not in the repository).

## Security

- No web page and no firmware upload over the network; updates only from this project's signed releases. (While the
  setup hotspot is up, ESPHome's setup page there also takes an update, and the display installs it only if it's
  signed with the project's key and not older.)
- The setup hotspot, Improv and Home Assistant adoption only in the 15 minutes after a start (power-on or a restart);
  Bluetooth setup only after a press of the BOOT button.
- No Home Assistant actions: leave "Allow the device to perform Home Assistant actions" off (it allows every action
  in Home Assistant, so a display whose firmware someone replaced over its USB port could unlock a door). The buttons
  send `esphome.smoker_display` events with the display secret; the Smoker integration (`display_events.py`) carries
  out only these, on the smoker controller's own entities: the pit target (within its range), Pause/Resume program,
  Turn the grill off/on, a food's Wrapped/Pulled switches, "topped up" (the controller's charcoal level to full) and
  "alert dismissed" (an event with the alert's tag, letters, digits and _ only, that the package uses to clear the
  phone's copy). The integration hands the secret only to devices
  running the smoker display's firmware, straight over their ESPHome connection (so it never goes through Home
  Assistant's actions, which the history database records), and again whenever the display comes back online or
  sends a command without it (a display that was reflashed or reset). Another ESPHome device can fire the event but
  isn't given the secret, unless its firmware reports the display's ESPHome project (the name is the device's own
  claim, so only adopt devices you trust).
- Anyone who can touch the screen can change the pit target, pause the program and turn the grill off or on (with the
  two taps). Put it where you'd put the grill's own control panel.
