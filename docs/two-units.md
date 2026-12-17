# Two units on one grill

From 1.10.0 you can run two units on the same grill: typically the **garage controller** (left near the grill, in
Bluetooth range) and the **smoker box** (the controller and the 3.5" screen in one, which you can carry into the
house). Each is a whole controller on its own; together they keep the same cook.

## What you get

- **Either one works alone.** Unplug the garage controller and the box connects to the grill itself (when it's in
  Bluetooth range) and carries on with the cook. Take the box indoors and the garage controller keeps running it.
- **The same cook on both.** The program, its step, the pit target, food names and targets, wrapped and pulled, the
  plan, curves, the journal, settings, the PIN, the AI settings and the grill photo are kept in step. A change made on one while the
  other was away reaches it when they meet again (the newer change wins).
- **One grill connection.** The grill takes one Bluetooth connection at a time. The unit that holds it (the garage
  controller when it can) passes the readings to the other and carries out its commands, so the box works from
  anywhere on the home Wi-Fi. If the holder goes away, the other takes the grill over within about half a minute.
- **One set of alerts.** Only the unit holding the grill sends phone alerts, files the cook in the journal and asks
  the AI advisor, so nothing arrives twice. (A unit still tells you about its own firmware update rolling back.)
- **The same page.** Open either unit's page (`http://gravity980.local` or `http://smoker-box.local`): they show the
  same cook.

## Pairing (once)

Both units on the same Wi-Fi. On either unit's page: **Setup › Second unit**. It lists the units it can see; tap
**Pair** next to the other one. Both units then show the same six-digit code (on the page, and on the box's screen in
its status line). Open the other unit's page, check it shows the same code and tap **Allow** there (or **Refuse**);
the request waits 90 seconds. Allow is a change on that page, so it needs that page's PIN if it has one. The unit you
pair *from* takes the other unit's cook and settings, so start from the new unit. Pair only with a unit you
recognise: if the other unit's page never showed your request and its code, what you paired with isn't it, so tap
**Forget** straight away.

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
- Nothing is shared until a person taps **Allow** on the unit that was asked, after checking both units show the
  same code: a device on the network can ask, but can't pair by itself. The asking unit commits to its key (sends a
  hash of it) before it sees the other's, so a device sitting in between can't choose its key to make the codes
  match: they would differ. One request waits at a time; Allow names that request, and two requests in the same unit's
  name are both refused (ask again). Allowing a request replaces the pairing this unit has now (the page says so).
- A connection counts only once it has shown the pairing key (its first sealed message checks out); a device that
  only claims to be the paired unit can't close the real link, keep it "online" or take a connection slot from it
  (at the limit an unproven connection gives way, then a request still waiting for Allow).
- The link carries readings, commands and settings: data only, never firmware or code. Updates stay signed and come
  from the release, as before.
- The notification tokens and the AI key are copied to the paired unit, so whichever unit holds the grill can send
  alerts. They travel only over the sealed link and stay write-only on both units (a page never shows them). The
  grill's Wi-Fi settings and each unit's own switches (local only, auto update, Bluetooth control) are not copied.
