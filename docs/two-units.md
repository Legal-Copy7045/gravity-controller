# Two units on one grill

From 1.10.0 you can run two units on the same grill: typically the **garage controller** (the bridge, left near the
grill, in Bluetooth range) and a 3.5" touch screen (Guition JC3248W535) you can carry into the house. From 1.14.0 the
screen comes in two choices; install either from the [web installer](https://smoker.suspicious-goose.com/):

- **Smoker Box**: the whole controller and the screen in one (`http://smoker-box.local`). It connects to the grill
  itself over Bluetooth when it's in range, or reads it through the paired garage controller, and works alone. The
  rest of this page is mostly about it.
- **Smoker Companion**: the screen for your garage controller (`http://smoker-companion.local`). It never connects to
  the grill itself: no Bluetooth is built in (the grill takes one Bluetooth connection at a time, and the garage
  controller holds it) and a saved grill IP address is ignored. It shows and controls the cook through the paired
  controller, from anywhere on the home Wi-Fi. Without Bluetooth it has more memory free for the screen and its page
  is quicker. See [the Smoker Companion](#the-smoker-companion) below.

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
- **The same page.** Open either unit's page (`http://gravity980.local`, `http://smoker-box.local` or `http://smoker-companion.local`): they show the
  same cook.

- **One time zone.** A unit with no time zone of its own (none from Home Assistant, none set on its page) takes the
  one the unit holding the grill uses, so both clocks agree. A zone set on either page is shared with the other.

## The Smoker Companion

- It is always the one following: it never takes the grill over, even while the garage controller is away (it then
  says it can't reach it, shows no grill readings, and the grill carries on as it was). It sends no phone alerts,
  files no cooks and never asks the AI advisor while paired: the garage controller does.
- Until it's paired it has no grill readings: pair it with the garage controller first (below).
- Readings from a Govee H5198 come from the garage controller, so a food slot set to an H5198 probe reads the same on
  both.
- Its Grill link settings (Bluetooth, the grill's Wi-Fi and IP address) are gone from its page; its Setup page says it
  works through the garage controller.
- **Switching** between the Smoker Box and the Smoker Companion: install the other one from the web installer
  *without* ticking "Erase device". The board keeps its Wi-Fi, Home Assistant's key, the PIN, the pairing, settings,
  the journal and its switch and number values; only its name and address change (smoker-box ⇄ smoker-companion), so
  Home Assistant finds it again as a new device (remove the old one). The companion ignores the grill it remembered
  as a Smoker Box; switching back finds it again. Updates then come from the firmware you installed.

## Pairing (once)

Both units on the same Wi-Fi. On either unit's page: **Setup › Second unit**. It lists the units it can see; tap
**Pair** next to the other one. Both units then show the same six-digit code (on the page, and on the box's screen in
its status line). Open the other unit's page, check it shows the same code and tap **Allow** there (or **Refuse**);
the request waits 90 seconds. Allow is a change on that page, so it needs that page's PIN if it has one. The unit you
pair *from* takes the other unit's cook and settings, so start from the new unit. Pair only with a unit you
recognise: if the other unit's page never showed your request and its code, what you paired with isn't it, so tap
**Forget** straight away.

**Forget** (two taps) unpairs both.

## When the units don't see each other

Neither unit lists the other under **Setup › Second unit** (the status says "no other unit found"):

1. **Both on?** Each page should open, and both must be on the same home network (the same Wi-Fi, or a wired
   network bridged to it): a guest network keeps devices apart.
2. **Type the address.** The units find each other with mDNS, which some routers and mesh systems don't pass between
   access points. Find the other unit's IP address (its page's address bar, the Smoker Box's Setup screen, or your
   router's device list), type it under **Setup › Second unit › Other unit's address** on this unit and tap
   **Look**. Within a few seconds it shows up in the list: tap **Pair**, then **Allow** on the other unit as above.
   The address is kept through restarts; clear the field and tap **Look** to stop looking there. Only an address on
   a home network is taken (10.x, 172.16–31.x, 192.168.x, 169.254.x), and the page's PIN is needed.
3. **Give it a fixed address.** If the router hands the other unit a new address now and then, reserve one for it in
   the router (a "DHCP reservation"). A paired unit also remembers where the other last answered and looks there
   every round, so after pairing it doesn't need discovery again unless the address changes.
4. **Still nothing?** Check the units' **Wi-Fi drops** and **Last restart** rows (Setup › This controller): a unit
   that keeps dropping off the Wi-Fi, or restarting, can't be seen for long. Move it nearer the access point, or
   check the router's logs for the reason shown.

The typed address only says where to look: pairing still needs the code and **Allow** on the other unit.

## Home Assistant

Home Assistant still has **one smoker**: the garage controller ("Smoker", entities `sensor.smoker_*`). The box shows
up as its own device ("Smoker Box" or "Smoker Companion"), and the controller gets a **Paired unit** status line. Alerts and cook events
come from whichever unit holds the grill, so the package's notifications work as before. The Smoker dashboard reads
the box's entities while the garage controller is offline; the package's automations and template sensors follow the
garage controller only.

## How it works (and what it can't do)

- The units find each other with mDNS (`_smokerpeer._tcp`, TCP port 6981), or at an address typed on the page, or
  at the paired unit's last working address (home-network addresses only, port 6981). Pairing exchanges keys (X25519); from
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
