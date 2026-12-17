# Two units on one grill

From 1.10.0 you can run two units on the same grill: typically the **garage controller** (left near the grill, in
Bluetooth range) and the **smoker box** (the controller and the 3.5" screen in one, which you can carry into the
house). Each is a whole controller on its own; together they keep the same cook.

## What you get

- **Either one works alone.** Unplug the garage controller and the box connects to the grill itself (when it's in
  Bluetooth range) and carries on with the cook. Take the box indoors and the garage controller keeps running it.
- **The same cook on both.** The program, its step, the pit target, food names and targets, wrapped and pulled, the
  plan, curves, the journal, settings, the PIN and the AI settings are kept in step. A change made on one while the
  other was away reaches it when they meet again (the newer change wins).
- **One grill connection.** The grill takes one Bluetooth connection at a time. The unit that holds it (the garage
  controller when it can) passes the readings to the other and carries out its commands, so the box works from
  anywhere on the home Wi-Fi. If the holder goes away, the other takes the grill over within about half a minute.
- **One set of alerts.** Only the unit holding the grill sends phone alerts, files the cook in the journal and asks
  the AI advisor, so nothing arrives twice.
- **The same page.** Open either unit's page (`http://gravity980.local` or `http://smoker-box.local`): they show the
  same cook.

## Pairing (once)

Both units on the same Wi-Fi. On either unit's page: **Setup › Second unit**. It lists the units it can see; tap
**Pair** next to the other one. If the other unit has a PIN, enter it when asked. The unit you pair *from* takes the
other unit's cook and settings, so start from the new unit.

**Forget** (two taps) unpairs both.

## Home Assistant

Home Assistant still has **one smoker**: the garage controller ("Smoker", entities `sensor.smoker_*`). The box shows
up as its own device ("Smoker box"), and the controller gets a **Paired unit** status line. Alerts and cook events
come from whichever unit holds the grill, so the package's notifications work as before. The Smoker dashboard reads
the box's entities while the garage controller is offline; the package's automations and template sensors follow the
garage controller only.

## How it works (and what it can't do)

- The units find each other with mDNS (`_smokerpeer._tcp`, TCP port 6981). Pairing exchanges keys (X25519); from
  then on every message is encrypted and authenticated (ChaCha20 + HMAC-SHA256) with that pair's key. A unit
  answers only the unit it's paired with.
- Pairing with a unit that has a PIN needs that PIN, checked as the page checks it (the same limit on wrong tries).
  A unit with no PIN can be paired by anyone on the network (like its page), but a pairing can't be taken over: it
  has to be forgotten first.
- The link carries readings, commands and settings: data only, never firmware or code. Updates stay signed and come
  from the release, as before.
- The notification tokens and the AI key are copied to the paired unit, so whichever unit holds the grill can send
  alerts. They travel only over the sealed link and stay write-only on both units (a page never shows them). The
  grill's Wi-Fi settings and each unit's own switches (local only, auto update, Bluetooth control) are not copied.
