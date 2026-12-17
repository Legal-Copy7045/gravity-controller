# One-box prototype (not released)

The controller (`../core.yaml`: Bluetooth link to the grill, programs, alerts, web page, Home Assistant API) and the
smoker display's screens on one Guition JC3248W535 (ESP32-S3, 16 MB flash, 8 MB octal PSRAM). Built only to see
whether one board can carry both. The screen files here are copies of `../display/` with clashing names changed
(`ob_*` ids, `set_text`); the released firmware does not use them.

Build: `esphome compile one-box.yaml` (needs a `secrets.yaml` like the controller's).

| Build (ESPHome 2026.11.1) | Internal RAM, static | Flash (app) | PSRAM, static |
|---|---|---|---|
| Controller alone | 96 KB | 1.73 MB | 1.69 MB |
| Display alone | 72 KB | 1.79 MB | 1.75 MB |
| One box | 107 KB (55% incl. IRAM) | 2.35 MB of 7.75 MB (29%) | 2.19 MB of 8 MB |

Still to measure on the real board: free internal heap with Bluetooth connected, LVGL drawing and the web page open;
a TLS request (AI, weather) at the same time; Bluetooth signal from inside the case; screen frame rate while the
controller is busy. The sync between two boxes (replicated cook state, the Bluetooth holder in charge) is not built yet.
