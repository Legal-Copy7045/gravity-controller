# Security: what's protected, and how much

This is a smoker controller on a home network. The aim is **convenient to use, not full of holes, and never a way
in for someone else's code**: the board must not become the first foothold in an attack on the rest of the house.
Reviews (the regression suite's security review included) judge findings against this, not against a bank's or a
power station's standards.

## Threat model

**In scope (guarded firmly):**
- **Someone else's code running on the controller.** A board that can be reflashed over the network is a foothold.
- **A web page in your browser** quietly changing the controller or reading its keys (cross-site requests).
- **Bad data from outside:** an AI answer, a shared cook record, the weather service, a Bluetooth thermometer or
  something pretending to be the grill. It may give wrong numbers, but it must not run code, crash the board in a
  loop, or push the grill outside safe limits.
- **Your keys** (AI, Pushover, Telegram, ntfy) leaking from the board, its page or its logs.
- **The release pipeline:** a tampered build, or the signing key leaking.

**Out of scope (convenience wins):**
- People you've let into Home Assistant, and devices you trust on your Wi-Fi. Anyone with a Home Assistant login can
  already work the grill; the controller doesn't try to tell your family apart.
- Someone already able to read your Wi-Fi traffic or holding the board in their hands.
- A determined attacker on your LAN who wants to annoy you (lock the page, run up an AI bill). These are limited
  where it's cheap to do so, and always recoverable (BOOT button, Home Assistant).

## Never a way in for code

| Way in | How it's closed |
|---|---|
| Firmware over the network | Only updates signed with this project's key are installed, never an older version. No LAN upload: no ESPHome OTA port, no upload on the device page. The signing key never meets the compile's third-party build code (CI signs in a separate job). |
| Firmware over USB | Physical access only (web installer). |
| Wi-Fi setup | The setup hotspot appears only for a new controller or one that can't reach its Wi-Fi, within 15 minutes of a start (power-on or a restart); Bluetooth setup needs a press of the BOOT button. While the hotspot is up, ESPHome's setup page there also takes a firmware update: installed only if it's signed with the project's key and not older (the same check as every update). |
| Home Assistant's API | Encrypted once Home Assistant adopts the controller. Before that, open for 15 minutes after power-on (to add it), and closed straight away when a device-page PIN is set. |
| The device page | Serves only its own files (nothing loaded from the internet); refuses requests from other websites; parses input with size limits; no file uploads stored except the grill photo (kept only if it really is a JPEG, PNG or WebP of at most 128 KB, and shown only to an unlocked page, as a picture that can't run anything). One exception you start yourself: searching for your town under Weather and time asks Open-Meteo's place search from your browser (type "latitude, longitude" instead to avoid it). Your grill photo's address (it opens the photo without a Home Assistant login) goes only to an unlocked page. The controller fetches a copy of the grill photo only from that Home Assistant address on the home network (`/api/smoker/grill_photo/image/`, nothing else), through the same capped request path. |
| Outgoing requests | From the controller's own requests (notifications, AI, weather, sharing): HTTPS with certificate checks, no redirects followed, answers capped at 64 KB (a longer answer is unreadable, never overruns) and parsed as JSON only. Its one request on the home network, Home Assistant's grill photo (only Home Assistant's photo address on a home-network host, checked exactly: host, path and query), follows no redirects, is capped at 128 KB and is kept only if its bytes are a JPEG, PNG or WebP. Firmware updates are downloaded by ESPHome's updater over HTTPS with certificate checks and installed only if signed with this project's key. From the Home Assistant integration (sharing, community averages, AI photo reading): HTTPS with Home Assistant's own certificate checks and its usual redirect handling, answers parsed as JSON and checked field by field before use. |
| AI answers and shared data | Treated as data: shown escaped, never run. An AI's cook program is checked before it's loaded: by the controller (pit capped at its "AI max pit", including what a keep step can ask for; no Turbo; no links), and by Home Assistant too (its own pit cap, no Turbo, no links; with controller firmware older than 1.4.4, which can't check it, keep steps are refused). A link is anything a phone would make tappable: http(s), ://, www. and any bare domain (any top-level domain, fullwidth dots included); both checks use the same rule (`tests/link_cases.txt`). Its one known false alarm is a sentence run on without a space in lower case ("rest.then slice"): the plan is refused and you ask again. A capitalised word after the dot ("foil.Be ready") isn't taken for a link. It's loaded, never started: you start it yourself. |
| The Home Assistant integration | Admin-only for installing the package (setting the PIN is offered to admins, but anyone with a Home Assistant login can reach the controller's own actions: they're trusted); photo uploads checked as images; no paths taken from requests; the dashboard's bridge only touches the smoker's own entities; the integration itself sets only the smoker units' "Grill photo URL" (the photo's home-network address) and, for the admin-only test grill, their "Grill IP address" (to Home Assistant's own address and back). |
| The smoker display (optional) | The same signed updates, setup window and BOOT-button Bluetooth setup as the controller; no web page and no firmware upload over the network. It never talks to the controller: it reads Home Assistant, and its buttons send `esphome.smoker_display` events signed with a secret the Smoker integration gave it; the integration carries out only the pit target (within its range), Pause/Resume program, Turn the grill off/on, the food Wrapped/Pulled switches and "topped up" (charcoal level to full), on the controller's own entities, plus an "alert dismissed" event with the alert's tag that the package uses to clear the phone's copy. It needs no Home Assistant actions (leave "perform actions" off, as for the controller: that switch allows every action, so a display reflashed over its USB port could otherwise do anything in Home Assistant). Power off and on still take the controller's two presses. Anyone at the screen can use those controls: put it where you'd put the grill's own panel. [display.md](display.md) |
| A second unit (optional, 1.10.0) | Two units find each other on the home network (mDNS, TCP port 6981; or at a home-network IPv4 address typed under Setup › Second unit, which needs the page's PIN, and the paired unit's last working address, 1.15.1: either only says where to look, pairing is unchanged) and pair by a tap on Pair on one and **Allow** on the other: an X25519 key exchange in which the asking unit commits to its key before seeing the other's (so nobody in between can choose a key to match the code), then both show the same six-digit code from the exchanged key and nothing is shared until a person allows it on the asked unit (a change on its page: its PIN if it has one); one request waits at a time, Allow names it by number, two requests in one unit's name are both refused, and a request expires after 90 s. After that a unit talks only to its paired unit, every message encrypted and authenticated (ChaCha20 + HMAC-SHA256); a connection counts only once a sealed message from it checks out, so a device claiming the paired unit's id can't close the real link or keep it online; at most 4 connections, the oldest unproven one (then a waiting request) giving way; frames size-capped. The link carries readings, commands and records (settings, plan, journal), each checked for size and version: data, never firmware or code. The notification tokens and AI key are copied to the paired unit (so whichever unit holds the grill can alert) and stay write-only there. A time zone or H5198 reading taken from the other unit is range-checked before use. The Smoker Companion (1.14.0) has no Bluetooth and no grill link at all: it reaches the grill only through its paired controller over this link, and never takes the grill over. [two-units.md](two-units.md) |
| The test grill (integration, 1.15.0) | A simulated grill Home Assistant runs only while **Smoker test grill** is switched on (off by default, never on after a restart, off by itself after 3 hours): a TCP server on Home Assistant's own home-network address, port 3333, that speaks only the 980's 16-byte status / 4-byte command protocol (anything else closes the connection), talks to one controller at a time and only from a private address, and opens no connections itself, so it can never send anything to the real grill. Its controls (the `smoker.test_grill` action, the switch, the "point the controller" button) are admin-only; it changes only the smoker units' Grill IP address, to Home Assistant's address and back. Someone on the LAN could connect to it while it runs and read simulated readings, or send it targets: it's a simulation, nothing real follows. [test-grill.md](test-grill.md) |
| Notification buttons | A one-time code per notification, valid only for that notification's buttons. |
| Build pipeline | Actions pinned to commit SHAs; every job's Python packages hash-pinned (the signing job installs only esptool and its own dependencies, in a fresh environment); release jobs separated; the signing job signs only files whose fingerprints the compile job handed it as a job output, and the release and the web installer publish only files whose fingerprints the signing job handed on; a release build uses no build cache; provenance attested. The signing key lives in the `release-signing` environment, which only the default branch may use: that's a GitHub setting (Settings → Environments), checked by hand each regression run. Left over: the small `changes`, `versions` and release-notes steps use the runner image's own PyYAML (GitHub's, not hash-locked here; it never meets the signing key); the compile itself downloads ESP-IDF and PlatformIO packages that their own tools check, not this project's hash locks |

## Convenience choices (deliberately relaxed)

- The device-page PIN is optional, can be set whenever you like, and keeps a browser unlocked for a week.
- Readings, and asking the AI (5 questions a day from a locked page), need no PIN.
- Home Assistant keeps its **Clear the device page PIN** and **Factory reset** buttons (the reset needs two presses
  within 10 s).
- Local only is off by default.
- Pairing two units asks for Allow on the unit that was asked only (the owner's choice, 2026-12-17). The unit you tap
  **Pair** on trusts that Allow, so pair with the unit you mean: if the other unit's page never shows your request
  and code, what you paired with isn't it, so tap **Forget** at once. A device that poses as your other unit could
  otherwise receive the settings the link copies (notification tokens, AI key, PIN), but only when you pair with it.

## What a security scanner sees in the integration

A Home Assistant security scanner reading `custom_components/smoker` may flag these; each is deliberate:

- **A server the developer runs** (`api.open-pitmaster.workers.dev`, `sharing.py`): Open Pitmaster, the anonymous cook
  sharing. It's off until you turn it on (Setup → Share cooks); what goes there is listed in
  [sharing.md](sharing.md). The community averages are read (a plain download, nothing sent) from GitHub
  (`pitmaster.suspicious-goose.com`, which passes on the file from its GitHub repository) whether or not you share. "Local only" stops both.
- **Files written outside the integration's folder**, all in your Home Assistant config folder: the package
  (`packages/smoker.yaml`, only when an admin runs `smoker.install_package`, with backups), scanned labels in the
  media folder (`smoker_scans`, so the AI task can read them), and the label scans, your grill photo and its address
  key in `smoker/photos/` (up to 1.6.0 this was `.storage/smoker_photos/`, moved once at start-up). The journal,
  sharing and replays use Home Assistant's own storage helper. Nothing outside the config folder is touched.
- **An address that works without a login** (`/api/smoker/grill_photo/image/<key>`): only your grill photo, so the
  controller's own page (which has no Home Assistant login) can show it. The address has a random 128-bit part that
  changes with every upload and is compared in constant time; a wrong or missing one gets "not found". Without an
  uploaded photo it serves nothing.

## Reporting

Found something that lets code in, or leaks a key? Open an issue (no details of an unfixed hole in public: ask for a
contact first).
