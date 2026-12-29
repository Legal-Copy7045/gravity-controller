# Changelog

## [1.16.0] - 2026-12-29

### Added
- **The bridge's RGB light is now a status light.** The small light on the ESP32-S3-DevKitC-1 shows how the
  controller is doing: **red, flashing** for an alarm (fire out, the pit running away, a food done or due off, a
  probe check, the grill lost mid-cook, the grill's own alarm), **purple, pulsing** while a pairing waits for Allow or
  an update installs, **amber** with no Wi-Fi, **blue** when the grill isn't connected and **green, breathing slowly**
  when all is fine. It is dim to start with (15 %). Setup › Maintenance on the device page (and Home Assistant) turns
  it off, sets the brightness, turns it off at night (alarms still show) and picks the pin it is on: GPIO48 on most
  boards, GPIO38 on v1.1 boards, so either board works with the same firmware. Bridge only: the Smoker Box, the
  Smoker Companion and the smoker display have no status light. [docs/status-light.md](docs/status-light.md)
- **Settings from the cooking screen.** The touch screens (the smoker display, the Smoker Box, the Smoker Companion)
  have a gear button at the top right of the cooking screen: Settings was only reachable from the Grill off screen,
  so during a cook there was no way to it. Its back arrow returns to the screen that fits.
- **A cook with no food probes** shows "No food probes in use" with **Pit history** and **Settings** buttons in place
  of an empty half screen; a named food without a reading says "No probe reading". [docs/display.md](docs/display.md)

### Fixed
- **An unpaired Smoker Companion showed the cooking screen** with no grill behind it (only the pit could be opened):
  the screen treats a cook as running while the program is Paused, and a program kept in the Companion's memory
  from an earlier cook comes back Paused after a restart and stays so. An unpaired Companion now always shows the
  Grill off screen, which says "Not paired yet" and where to pair it.
- **The Smoker Box's and the Smoker Companion's screens say what's true.** The header says "Grill through the
  garage controller" when the grill is read through the paired unit (it said "Grill on Bluetooth"), and on the
  Companion "Not paired with the garage controller", "Can't reach the garage controller" or "Grill not connected to
  the garage controller" in place of "Grill not connected". Its Settings screen shows "Garage controller: paired" or
  "not paired" with the paired unit's status line (drawn without the characters the screen's font lacks). The smoker
  display keeps its Home Assistant wording.

### Changed
- The prebuilt firmware's shared part moved from `firmware/gravity980-bridge.yaml` to `firmware/controller.yaml`
  (the bridge, the Smoker Box and the Smoker Companion build on it); `gravity980-bridge.yaml` adds the status light.
  Your own ESPHome configuration keeps including `core.yaml` as before.
## [1.15.1] - 2026-12-29

### Added
- **Pair by address when the units don't find each other.** Setup › Second unit has a new "Other unit's address"
  field and a **Look** button: type the other unit's IP address (on its screen, its page or your router's device
  list) and it shows up in the list as if it had been found, then Pair, the code and Allow on the other unit work as
  before. Only a home-network IPv4 address is taken, it needs the page's PIN like any other Setup change, and it is
  kept through restarts. Once paired, each unit also remembers where the other last answered and looks there every
  round, so a restart doesn't depend on discovery again. Pairing itself is unchanged: the address only says where to
  look.
- **Why a unit keeps falling off the Wi-Fi.** A new "Wi-Fi drops" diagnostic (how often the Wi-Fi dropped since the
  start, and the router's or chip's reason for the last drop) and the existing "Last restart reason" now show on the
  device page under This controller / This Smoker Companion, so a drop and a restart can be told apart. The log (USB
  or Home Assistant) now says what discovery sees: each change in what mDNS finds (and once a minute), each typed or
  remembered address that doesn't answer and why, and each Wi-Fi drop with its reason.

### Changed
- When nothing is found, the second-unit status says what to do: "Not paired · no other unit found. If it's on, type
  its address on this unit's page under Setup › Second unit" (or that nothing answers at the address typed).
- The Smoker Companion keeps its Wi-Fi awake (no power saving): light sleep, ESPHome's default on the ESP32, can miss
  the other unit's discovery answers. The bridge and the Smoker Box keep the default, which ESP-IDF needs while
  Bluetooth shares the radio.

## [1.15.0] - 2026-12-28

### Added
- **Test grill: try everything without the real grill.** The Smoker integration can now play the grill: switch on
  **Smoker test grill** (Setup › Maintenance on the Smoker page) and Home Assistant runs a simulated Gravity 980 on
  its own home-network address; the controller is pointed at it (its Grill IP address is recorded and put back when
  the test grill stops). A card at the top of the page sets the speed (1× to 60×), the pit and food temperatures,
  the lid, running out of charcoal, the fire going out and a dropped connection, and loads a scenario: a brisket with
  a stall, hot and fast, or a fire that goes out. It turns itself off after 3 hours and is never on after a restart.
  Test cooks stay out of the journal and are never shared, and the package's notifications start with "TEST:" while
  it runs. The controller can't tell a test grill from the real one, so it keeps a test cook in its own history:
  [docs/test-grill.md](docs/test-grill.md) says how to avoid that. Admin only; update the Smoker package with the
  integration as usual (it adds the "TEST:" prefix).

### Changed
- `tools/fake_grill.py` now runs the integration's copy of the simulated grill (`custom_components/smoker/grill_model.py`),
  so the project's tests and the test grill behave the same.

## [1.14.0] - 2026-12-28

### Added
- **Two choices for the 3.5" touch screen: the Smoker Box and the Smoker Companion.** The **Smoker Box** is the one
  you have now (the controller and the screen in one, own Bluetooth, works alone) and carries on updating as before.
  The new **Smoker Companion** is the screen for your garage controller: it never connects to the grill itself (no
  Bluetooth built in, and no grill IP link), so it never competes with the garage controller for the grill's one
  Bluetooth connection. Paired with the garage controller, it shows and controls the cook through it, never takes the
  grill over and sends no alerts of its own. Without Bluetooth the internal memory the Bluetooth stack takes while it
  runs is free for the screen and Wi-Fi, so Wi-Fi's code runs from internal memory again and its page is quicker. Its Setup page says
  "works through" the garage controller and drops the Bluetooth and grill Wi-Fi settings. Install either from the
  web installer (**Install the Smoker Box** / **Install the Smoker Companion**); switching between the two without
  "Erase device" keeps Wi-Fi, the PIN, the pairing, settings and the journal (only the name and address change:
  smoker-box.local / smoker-companion.local). Govee H5198 readings reach it from the garage controller.

### Changed
- **Paired units share the time zone.** A unit with no time zone of its own (none from Home Assistant, none set on
  its page) takes the one the unit holding the grill uses, so the box's clock no longer shows UTC (GMT) when the
  garage controller knows the local time. Setup › Your time zone says "from the paired unit".

### Fixed
- **"Turn the grill on" says why it can't.** With no grill connection, each tap used to ask for "one more tap"
  and the second tap then failed without a word on the screen, so it looked as if the taps weren't counting. Now
  the first tap says at once that the grill isn't connected (on the button itself, and on the device page) and
  nothing waits for a second tap. On the Smoker Companion, if the garage controller can't send it, the screen shows
  the controller's reason.
- **HTTPS requests on the Smoker Box no longer fail for want of internal memory** ("esp-aes: Failed to allocate
  memory"): its encryption now runs in software, which needs no internal-memory buffer per request.

## [1.13.4] - 2026-12-28

### Fixed
- **The smoker box's screen draws cleanly.** In 1.13.3 parts of each redraw were dropped, so bits of the previous
  screen and stray coloured blocks stayed on it ("DMA TX underflow" in its log): the screen link was faster than
  the box's external memory could feed it while Wi-Fi was busy. It now runs at half the speed, which is still
  far quicker than the screen needs. Install it again from the web installer (**Install the smoker box**).

## [1.13.3] - 2026-12-28

### Fixed
- **The smoker box's screen updates and it joins Wi-Fi reliably.** 1.13.2 got it through start-up, but it still ran
  short of internal memory: the screen stayed on its first picture ("Failed to allocate priv TX buffer" in its log)
  and a Wi-Fi sign-in could crash it. The screen now reads its picture straight from external memory, more of the
  box's memory use moves there, and Wi-Fi's code no longer takes internal memory. Its log now shows the free memory
  every 30 seconds. Install it again from the web installer (**Install the smoker box**); settings are kept.

## [1.13.2] - 2026-12-28

### Fixed
- **The smoker box starts properly.** On the first real board it ran out of internal memory: Bluetooth didn't
  start, the screen froze on its first frame and stopped answering touches, its page and Home Assistant couldn't
  reach it, and it kept restarting (which also closed Home Assistant's setup window). The box now keeps anything
  large, Bluetooth, Wi-Fi and secure connections in its 8 MB of external memory. Install it again from the web
  installer (**Install the smoker box**); your Wi-Fi and settings are kept.

## [1.13.1] - 2026-12-28

### Fixed
- The goose on both dashboards is the real, shaded artwork now, by the grill and over the firmware row in Setup. 1.13.0
  showed the flat, four-color drawing made for 3D printing.

## [1.13.0] - 2026-12-27

### Added
- **The suspicious goose keeps an eye on the grill.** On both dashboards he stands beside the grill (the drawing or
  your own photo) while it's off or not connected and there's nothing to watch. He leaves when a cook is running, a
  food probe is reading or the alarm is on, and when the page can't tell whether a cook is running.
- He also peeks over the firmware row in Setup.

### Changed
- Links to the project, its documentation and its issues use the GitHub account's new name, `suspicious-goose`. The
  old links still work, and nothing needs setting up again.
- On the Home Assistant dashboard, "Skip step" and "Stop" need a second tap, as on the controller's own page.

### Fixed
- **A pit temperature set by hand survives a dropped connection.** After a program had finished or was paused, a brief
  loss of the link to the grill could set the pit back to the program's old temperature and report that the grill had
  lost power. The controller now goes only by the target the grill itself last reported.
- After a power cut, a keep-warm step no longer moves the pit before the controller has decided whether the cook goes on,
  and a second power cut during the recovery no longer leaves a running program paused.
- "Skip step" on a program paused by a manual pit change goes on at the program's temperature (and with its Turbo),
  instead of pausing again half a minute later.
- Sharing with Open Pitmaster: a cook that can't be shared, or that the service refuses, no longer holds up the others;
  a lost reply no longer sends a cook twice or loses the key that deletes it; and "Remove my shared cooks" also covers
  cooks that were still being sent.
- The community averages load within the hour after Home Assistant restarts, instead of up to 12 hours later.

### Security
- "Local only" is followed the moment it's switched, so turning it on just before the controller goes offline counts.
- Two paired units only call home-network addresses they find on the network, and only a few at a time.
- An AI program that is both too long and contains a link is no longer quoted in the "not loaded" notification.
- Photos lose their JPEG comment along with the rest of their metadata.
- A release is only made when GitHub clearly says the version isn't out yet; a network error stops it instead.

## [1.12.1] - 2026-12-27

### Changed
- **New update address.** The controller, the display and the one-box look for firmware updates at
  `smoker.suspicious-goose.com`, which is also the web installer's new address. The files are the same ones as before,
  and the old address keeps working for devices that haven't updated yet.
- The community averages come from `pitmaster.suspicious-goose.com`, which passes on the same file from Open Pitmaster's
  GitHub repository.

## [1.12.0] - 2026-12-18

Both dashboards, from the walkthrough of 1.11.3.

### Changed
- **One "Add food".** Plan › Foods has one "Add food" button; when the AI can read labels it offers "Read a label
  (photo)" or "Type it in". A probe that's reading but isn't on a food yet offers "New food" (no second "Add food").
- **"Program" instead of "Build the cook".** Plan's second step is now "Program" (the temperature steps), and its
  button while a program runs is "Change the program".
- **Bigger program buttons.** Pause, Skip step and Stop are full-size taps with more room between them, and Stop sits
  at the far end, away from the others.
- **Phones: less to scroll past.** On the Home Assistant dashboard the hero's cook details (how steady the pit held,
  the last lid opening, the weather and Coming up) fold behind one line on a phone, so the section bar comes up
  sooner; they stay open on a wider screen. The section bar says "Temps" on a phone so more of it fits.
- **Phones: full-size buttons.** Every button on both dashboards is at least 44 px tall on a phone.
- **Back from Setup returns you where you were** on the cook page, not to the top.
- Controller page: when its firmware can't take a cook program, Plan's Program step shows only that reason and the way
  to update (no tabs or AI prompt).

## [1.11.3] - 2026-12-18

Fixes from the full check of 1.11.2.

### Security
- **The controller checks Home Assistant's photo address exactly.** It used to check only the start of the path, so a
  `?` before the path or `..` in it could point the fetch at another address on the home network. Now it accepts only
  a plain home-network host and port, the path `/api/smoker/grill_photo/image/<key>`, and the `v`, `c` and `size`
  settings.
- The home-network rule (the photo fetch and "local only") no longer counts a dotless host starting with a digit, such
  as `0x08080808`, as a home-network name: the network stack reads it as an internet address.
- Pairing two units: a stream of pairing requests from another device can no longer keep cancelling a real request.
  The "one request every few seconds" limit is now checked before a waiting request is closed; two requests in one
  unit's name are still both refused, however close together.
- docs/security.md and CLM-009 now describe the photo fetch: no redirects, at most 128 KB, kept only if it is a JPEG,
  PNG or WebP.

### Fixed
- Controller: an error from the photo upload on its page (for example "Not a photo") came back garbled. It now comes
  back as a proper message.
- Controller: a photo fetch dropped because too many requests were waiting no longer stops photo fetches until a
  restart. It is tried again in 10 minutes.
- Controller: a stored photo that can't be loaded at start-up is fetched again from Home Assistant.
- Controller page: a photo the browser can't show now falls back to Home Assistant's photo, then to the drawing.
- Home Assistant: sending the photo's address no longer fails when a unit disappears while it runs. Two units asking
  for the small copy at the same moment no longer get in each other's way.

### Changed
- Setup on both dashboards: Basic now has a "More settings" row with a button to switch to Advanced. "Go to Foods" on
  the controller page opens Plan › Foods, as it already did on Home Assistant's dashboard. The charcoal buttons say
  what they log, for example "Level now: ¼".

## [1.11.2] - 2026-12-17

### Fixed
- **A controller with a grill photo stored could fail to come back after a restart (1.11.1).** It loaded the photo
  into the small internal memory that Wi-Fi and Bluetooth need, before turning on the rule that puts large buffers in
  its 8 MB PSRAM. That rule now comes first, and the photo is loaded only into PSRAM.
- Home Assistant: the integration's timed send of the photo's address (a minute after start-up, then every 10
  minutes) ran on a worker thread, which Home Assistant refuses; it now runs in Home Assistant's event loop.

## [1.11.1] - 2026-12-17

### Fixed
- **The grill photo keeps its transparent background on the controller.** The controller's copy was a JPEG, so a
  cut-out photo showed on a white box (it loaded transparent from Home Assistant, then turned white). A photo with a
  transparent background is now kept as WebP, both the copy from Home Assistant and one uploaded on the controller's
  page; the controller fetches the new copy by itself.
- **No need to open the dashboard.** The integration now gives the controller (and a paired box) the photo's
  home-network address itself: at start-up, after an upload or removal, and every 10 minutes. The upload's answer
  also carries that address, so the dashboard passes it on even when opened from outside the home network.

## [1.11.0] - 2026-12-17

The grill photo without Home Assistant.

### Added
- **The controller keeps its own grill photo.** Setup › Grill photo on the controller's page: upload one there, or
  the photo uploaded on Home Assistant's Smoker dashboard is copied to the controller over the home network (a small
  copy, at most 960 px). The grill drawing becomes your photo with the readings pinned on it even while Home
  Assistant is down or the page is opened away from it, and it survives a restart. A paired unit gets the same photo.
  With a PIN set, the photo shows only on an unlocked page. Remove (two taps) brings back the drawing.

### Changed
- Home Assistant gives the controller the photo's home-network address (and a small copy of it), so the controller
  can fetch it; the photo's internet address no longer leaves the controller's page showing the drawing.
- A factory reset also erases the grill photo.

## [1.10.0] - 2026-12-17

Two units on one grill, and the smoker box: the controller and the touch screen in one.

### Added
- **Two units on one grill.** Leave the garage controller near the grill and carry a second unit around the house:
  they find each other on the home Wi-Fi and pair from Setup › Second unit: tap Pair on one, check the other shows
  the same six-digit code and tap Allow there. They keep the same cook (program and step, pit target, food names, targets,
  wrapped and pulled, the plan), the same settings, PIN, curves and journal; a change made while one was away reaches
  it when they meet again. The grill's one Bluetooth connection is held by one unit (the garage controller when it
  can), which passes readings to the other and carries out its commands; if it goes away, the other takes the grill
  over and carries on the cook, and hands it back when it returns. Only the unit holding the grill sends phone alerts,
  files the journal and asks the AI. Either unit works alone. See docs/two-units.md.
- **The smoker box:** the controller and the 3.5" touch screen (Guition JC3248W535) in one, from the web installer.
  It runs everything the controller does, with or without Home Assistant, and its screen acts on its own controller.
- Home Assistant: a **Paired unit** status line on the controller.

### Changed
- Home Assistant still has one smoker: the integration hands its secrets to the box too, carries out the smoker
  display's buttons on one connected unit (paired units pass them on), accepts alerts from whichever unit holds the
  grill, and the Smoker dashboard reads the box's entities while the garage controller is offline. The package's
  automations follow the garage controller, as before.
- The smoker display's firmware is split into its screens and its Home Assistant inputs (the box shares the screens);
  nothing changes on the display.
- A firmware update that rolls itself back is reported by the unit it happened on, even while the other unit holds
  the grill; a PIN set on one unit closes the other's setup window too; Setup's button to Plan › Foods reads
  "Go to Foods" on both dashboards.
- Pairing hardened after the full check: the asking unit commits to its key before seeing the other's (nobody in
  between can match the codes), one request waits at a time and Allow names it, two requests in one unit's name are
  both refused, and a waiting request gives way when the paired unit needs the connection slot; a request that
  never shows its key gives way to the next one.
- Dashboards: the controller's Setup links to the Smoker dashboard (when it knows its address); Plan's buttons read
  "Load plan" and "Add food"; the temperature chart no longer shows an empty reading label in its corner; the
  journal's stars and taste tags are larger on a phone.
- Dashboards (your choices from the walkthrough): the AI section stays out of the page and the section bar until the
  AI is set up (on the controller a provider and key, in Home Assistant the Smoker package); while a program runs the
  cook builder folds behind "Change the plan" and only Pause or Resume, Skip step and Stop show (Start only when
  idle); on a phone, Build it yourself opens first and its step editor folds under "Adjust the steps", so a preset
  and Start program are the quick way to start a cook.

## [1.9.1] - 2026-12-17

Both dashboards, from the 1.9.0 walkthrough.

### Changed
- **Setup is the section bar's last entry** (with the gear), in Basic too, instead of a separate button beside
  Basic / Advanced: on a phone it's where the other sections are.
- **Journal notes save themselves** a moment after you stop typing and when you leave the box; there's no Save notes
  button any more. Stars and "How was it?" already saved on tap.
- **One place for a food's cut, weight and probe:** Plan › Foods ("Edit food" on its Food card). Home Assistant's
  Setup › Probe sources now shows which probe each food reads, with **Go to Foods**, instead of a second probe menu per
  food (the Home Assistant thermometer picker stays there, as on the controller).
- The program editor's "Watch" is now **Follow food**, and a Food card's button is **Edit food**.
- The walkthrough's per-section pictures no longer show the sticky section bar over the top of each section.

## [1.9.0] - 2026-12-17

The smoker display grows up, and four walkthrough points on both dashboards.

### Added
- Smoker display: an **alarm** for alerts through a small speaker on the board's speaker header (a chime for an alert
  worth a look, repeated every 15 s for up to 10 minutes for an urgent one). **Got it** (or **Show the cook**) stops it
  and also clears the same alert on your phone (Home Assistant companion app). Alarm sound on/off in Settings.
- Smoker display: **dims** after a minute without a touch and turns **off** after 5 minutes when nothing is cooking;
  an alert or a touch wakes it (a touch on the dark screen only wakes it). A separate **night brightness** (10 PM to
  6 AM).
- Smoker display: a **glance screen** during a cook (after a minute untouched): the pit in big digits, the target, the
  first two foods with their finish times, timers and charcoal.
- Smoker display: the kitchen **timer** and the **rest** timer count down on screen; the end of the rest rings and
  shows as an alert.
- Smoker display: **Topped up** for the charcoal (Grill off screen and the pit history, two taps), and **I topped it
  up (full)** on a charcoal alert.
- The controller's Last alert carries the alert's tag, so the display can clear the phone's copy.

### Changed
- Both dashboards: the charcoal log has three choices, **Level now**, **Topped up to** and **Finished with**, with a
  line saying when to use each (Started at and Added are gone: Topped up to covers lighting it).
- Both dashboards: **Serve by** is a time of day (the next time it comes round: today, or tomorrow once it has
  passed), shown with "today" or "tomorrow".
- Both dashboards: on a phone the section bar's edges fade where more sections are off to the side.
- Both dashboards: one name per probe: a food's probe is "Food 1 (Grill probe 1)", and a slot that reads but isn't
  on a food says "No food assigned" instead of "No probe" (on the display too).

### Fixed (found by the 1.9.0 full check before release)
- Smoker display: dismissing the display's own Rest complete alert could let an old, already dismissed controller alert
  come back and ring again when the display reconnected to Home Assistant. Rest complete also no longer covers an
  urgent alert that is still on screen.
- Controller page: changing only the Rest minutes no longer re-saves Serve by (a late cook could have its serve time
  moved to the next day).
- Smoker display: "I topped it up (full)" is offered only on low-charcoal alerts, not on "fire may be out" (which can
  also mean a jam or ash). Home Assistant logs a warning when a top-up from the display reaches no controller.
- The walkthrough now checks the Setup button's label against the Setup page.

## [1.8.1] - 2026-12-17

The owner's choices from the 1.8.0 walkthrough, and its clear fixes.

### Changed
- Both dashboards: **Setup** is a gear button next to the Basic/Advanced switch instead of a chip in the section bar,
  and the switch is no longer shown on the Setup page.
- The "Cook" section is now **Plan** (section bar and heading); headings match their chips ("AI", "Journal").
- Journal entries fold: tap a cook to see its stars, notes and buttons (the newest unrated cook starts open).
- "Start timer" and "Start program" say what they start; a food's folded extras are "Food details".
- The charcoal level reads "set the level" (and opens Charcoal) instead of "no level".

### Fixed
- The link check (controller and Home Assistant) now counts capitalised domains with newer endings, such as
  `Smoked.Recipes` or `Brisket.Guru`, as links, while "203F.Rest it" stays text.
- The controller's "Setup › Maintenance" and "Setup › AI" hints are links that open those cards.
- Home Assistant's Setup page links to the controller's own page when Home Assistant knows its address.

### Fixed (from the full check of this release)
- The smoker display gets its secret again whenever it comes back online or sends a command without it (a display
  that was reflashed or reset used to ignore every button until Home Assistant restarted), and a refused command is
  logged as a warning.
- The display's and the controller's secrets are handed over straight over the device's ESPHome connection, only to
  devices running this project's firmware: no longer through Home Assistant's actions, which kept them in the history
  database (and backups), and no longer to any ESPHome device that declares an action with the same name.
- The display firmware's header and the manual test now say to leave "perform Home Assistant actions" off.
- Both dashboards: "Edit the steps by hand" (was "Advanced: edit the steps", which read like the page's Advanced
  mode); the Home Assistant Charcoal heading matches its chip; the controller's Plan offers "Set up the AI" when the
  AI isn't set up.

## [1.8.0] - 2026-12-16

### Added
- **Smoker display**: firmware for a 3.5" touch screen (Guition JC3248W535, landscape) that shows the cook and has the
  main controls, through Home Assistant (docs/display.md). Screens: the cook (pit, target with -/+, up to three foods,
  the program, Pause/Resume), one food (estimate, range, rate, Wrapped it / Pulled it), the pit history (a graph of
  the last hour, three hours or the whole cook against the target, with the average, low/high and time within the
  band), alerts, grill off (turn it on, settings), turning the grill off (the controller's two presses) and the last
  readings when the connection drops. Signed and updated over the air like the controller; installed from the same
  web installer.
- The controller has a **Last alert** entity (the newest alert worth a look), which the display shows.
- The Smoker integration carries out the display's buttons: the display sends `esphome.smoker_display` events signed
  with a secret the integration gives it, and the integration acts only on the controller's pit target, program,
  power and food Wrapped/Pulled entities. So the display, like the controller, needs no "perform Home Assistant
  actions" (that switch allows every action).

### Fixed (from the full check of this release)
- The link check (controller and Home Assistant) now counts a bare IP address (`203.0.113.5`) as a link, and both
  agree when a letter such as `é` or `获` follows a domain.
- A Telegram token saved by older firmware with a stray character is no longer sent (it would have been put in a URL
  that ESP-IDF can log): the notifications page says to enter it again.
- Docs: the setup window follows every start (power-on or a restart); the setup hotspot's page takes only signed, not
  older updates; the build steps that use the runner's own PyYAML.

## [1.7.1] - 2026-11-30

The owner's choices from the 1.7.0 walkthrough, and its clear fixes.

### Changed
- Each Food card has one **Edit** button, on a row with the food, its weight and its probe; it opens the food in
  Cook › Foods, where the probe is changed too.
- **Setup** has no section bar and one "← Back to the cook", at the top; a line at the top says what's set on the other
  dashboard instead.
- **Basic mode's Setup** shows only Connection and "Resume after a power cut" (and Unlock on a locked controller
  page); everything else is under Advanced. Get started's links switch to Advanced when they need to.
- The Cook section's first card is called **Foods** (was "What's cooking").
- The Home Assistant dashboard's Charcoal section is headed **Charcoal and upkeep**.
- Controller page journal: one "How was it?" open at a time, and a closed one stays closed.

## [1.7.0] - 2026-11-30

What the full check of 1.6.3 found (fixed without asking, per the project's rule), and the owner's choices from its
walkthrough.

### Changed
- **Sharing in one place.** "Share my cooks" stays in Setup; the journal says whether sharing is on (with a button to
  Setup) and each cook has "Contribute this cook" / "Don't contribute". "Share image" is the picture.
- **Which probe a food reads** is set on its Food card only ("Change probe"); the controller's Setup no longer has a
  per-food probe menu.
- **The AI tab** is on the controller's page too (before the AI is set up it says how, with a button to Setup).
- **Setup in folded groups** with the same headings on both dashboards: Connection, Notifications and weather, Cook
  data, AI, Safety, Maintenance (only Connection open).
- **Charcoal bags and upkeep** (ash pan, grease tray, door gasket) are in the Charcoal section on the Home Assistant
  dashboard, not Setup.
- Clearer buttons: "Edit food", "Change probe", "Edit <food>"; "Remove this cook" sits at the end of an entry and
  needs a second tap (now on the Home Assistant journal too, admins only).
- The section bar no longer covers a section's heading; the star rating stays on one line on a phone; number fields
  bring up the number keyboard; Basic mode says what's under Advanced; the star buttons read "1 star"; the controller's
  Thermometers card has a button to the Food section.

### Fixed
- An AI plan whose pit was brought down to the AI max pit could wait forever for a pit it couldn't reach (`pit 600
  until pit >= 590`); it now waits for the AI max pit less 5 degrees. A sear with a notification is handled like one
  without.

### Security
- "No links" in AI programs: the controller and Home Assistant use one rule for bare domains, with any top-level
  domain in any case (smoke.page, tips.live, t.co/x, m.example.com, Smoke.Shop, evil.Com/x), hosts joined with an
  underscore, IP addresses with a path or port, and fullwidth dots, checked against one shared test table. Only a
  capitalised everyday word after a run-on full stop ("foil.Be ready") isn't taken for a link.
- The controller refuses a Telegram bot token that isn't a token's shape (it goes into the request's address, and an
  address ESP-IDF can't read was written to its log with the token in it).
- A cleared or replaced device-page PIN no longer leaves the last unlocked address trusted.
- Release builds: the real signing key is used only by a run that will really release, and the release's provenance
  is attested only after the fingerprint check (the separate attest job is gone).
- Sharing's shutdown runs on Home Assistant's event loop; the test build no longer logs notification URLs.

## [1.6.3] - 2026-11-30

### Security
- The integration tests' Python environment names Pillow 13.0.0 in its requirements too, so GitHub's dependency
  graph stops reporting the vulnerable 12.3.0 that Home Assistant's test framework pins (43 alerts). Only CI uses it.

### Changed
- Project standard 1.4.0: `python3 regression/run.py full-check-due` says when a release needs a full check first
  (the security-sensitive files are listed in `regression/profile.yaml`); the shared workflows are pinned at v1.4.0.

## [1.6.2] - 2026-11-29

### Changed
- The controller's firmware is built with ESPHome 2026.11.1 (was 2026.11.0).
- `actions/download-artifact` 8.0.2: a download whose fingerprint doesn't match now fails the build.

### Fixed
- A Dependabot update merged on 29 Nov had rebuilt the Python test and build locks the wrong way: it left packages
  out of the firmware build's lock (the next release build would have failed) and took Pillow in the integration
  tests back to 12.3.0, which has known vulnerabilities (86 alerts). Every lock is rebuilt with its own uv command,
  with Pillow 13.0.0.

### Security
- Dependabot's updates merge themselves only after this repository's own CI has passed on that exact commit (project
  standard 1.3.0's auto-merge, run after CI); before, an update could merge as soon as it was opened while `ci-result`
  wasn't yet a required check. The secret scan's image is pinned by digest and its allowlist always comes from `main`.
- Dependabot no longer updates the Python locks (it can't rebuild them as they're made); the weekly maintenance
  relocks them, and Dependabot's security alerts still watch them. GitHub Actions updates continue as before.

## [1.6.1] - 2026-11-28

### Changed
- The integration keeps its photos (scanned labels, your grill photo and its address key) in its own folder,
  `smoker/photos/` in the Home Assistant config folder, instead of Home Assistant's `.storage` folder, where Home
  Assistant keeps its own settings and logins. Existing photos move there by themselves at the first start, and the
  grill photo's address stays the same. (Flagged by a Home Assistant security scanner.)
- `docs/security.md` explains what such a scanner sees in the integration: the opt-in Open Pitmaster server, the
  files it writes in the config folder, and the grill photo's address that works without a login.
- The regression suite follows project standard 1.2.0: findings with a clear fix go into the next release.

## [1.6.0] - 2026-11-27

Nothing changes on the controller, in the integration or in the package: this release moves the build, the release
and the regression suite onto the owner's project standard (`.github/standard.yaml` says what's kept beyond it).

### Changed
- CI is one workflow, `ci.yml`, with **`ci-result` as the one check to require**: pull requests (nothing while a
  draft; the slow groups only when their files change, `.github/changes.yaml`), a push to `main` that releases, and a
  weekly full run on Sunday. Working-branch pushes run nothing. A release is still built, tested, signed, attested
  and published exactly as before.
- The privacy checks run through the standard's shared workflow (this repository's own guard, loaded from `main`);
  a secret scan (gitleaks) checks every pull request's commits, and the whole history weekly.
- The simulated-grill tests run in two parts instead of four (fewer repeated set-ups); every job has a time limit and
  artifacts are kept 3 days.
- CodeQL runs weekly and on demand through the shared workflow; Dependabot weekly on Sunday, grouped minor and patch
  updates merge themselves once `ci-result` passes (majors wait for the weekly maintenance).
- `.github/versions.yaml` lists where the version lives; `.github/upstreams.yaml` the versions pinned by hand
  (ESPHome, Home Assistant, Python, Playwright) for the weekly maintenance.
- The regression suite answers the standard's commands (`run.py check`, `brief`, `report`, `log`, `summary`,
  `manual`) and the global `/regression`, `/walkthrough` and `/full-check` replace this repository's own copies:
  `regression/profile.yaml`, `claims.yaml` (16 security claims) and `published.yaml` are new; every check ID stays.

## [1.5.0] - 2026-11-26

Everything the first full check (regression, three security reviews, the desktop and phone walkthrough) found.

**Fixes**
- An AI plan's sear: every step after it that sets no pit of its own goes back to the program's own pit (a `turbo off`
  with a notification, or one dropped as the last step, left the pit at the AI max pit).
- A keep-warm program restored after a restart ends with the cook even if Pause, Resume or Skip were pressed while the
  controller was deciding whether to resume.
- Plan with AI asks for the unit on every temperature (`250F`), so a °C controller with a US-units Home Assistant (or
  the other way round) gets the plan it was meant to; the "plan ready" notification shows what the controller loaded.
- Food names group the same way everywhere (case doesn't matter on the controller either).

**Security** (none was critical or high; docs/security.md)
- The release build checks the fingerprints of what it signs and publishes (the signed images and the web installer
  can only be what the build made), uses no build cache, and every job's Python packages are hash-locked.
- A label photo from a locked page counts against its 5 questions a day; photos are checked character by character.
- "No links" in an AI's program also catches bare web addresses (example.co/x); a refused plan's notification doesn't
  repeat the link.
- Your grill photo's address goes only to an unlocked page (it opens the photo without a Home Assistant login).
- An AI plan asked from a page without the PIN no longer opens itself in your step editor; it says who asked.
- The PIN lockout remembers your own device across a restart.
- CI's Home Assistant checks run on Home Assistant 2026.11 and the integration tests on 2026.10 (Python 3.14), both
  hash-locked with no known vulnerabilities (the 2026.2 test framework they used pinned some).
- The integration's sharing timer is cancelled when Home Assistant stops.

**Both dashboards**
- The "Now" section is gone: cook time and the weather are in the header. The menu says Temperatures, like the
  section; the hopper card, the AI cards ("Second opinion", "Recommendations") and "Save notes" have the same names on
  both pages; one "Ask now".
- Food cards show the probe, cut and weight with Change, which opens the food in Cook > What's cooking (one place to
  set them). A probe that's reading can join a food that's already there ("Add to Turkey"). One "Read a label" button.
- Cook reads 1, 2, 3; "Load and start" when nothing is running; the serve time saves as soon as you set it.
- The journal shows the last three cooks; "How was it?" opens only on the newest one not yet rated; notes in a proper
  box; bigger stars; "Don't share" instead of a second "Not this one". Sharing settings are in Setup on both pages.
- Setup: "Back to the cook" at the bottom too; a switch row toggles from anywhere on the row; in Basic, settings for
  features Basic hides are under "More settings".
- Phones: fields don't zoom the page; bigger buttons (food targets, timer, section bar); the chart's range under its
  heading and a tap-and-drag readout of the chart; charcoal logging as buttons; the food temperatures under the pit
  target; number keypads where they fit.

## [1.4.10] - 2026-11-26

*What's cooking* lists your food, not the controller's six food slots, and one food can have several probes.

- Both dashboards: each food is one line (name, cut, weight, and each probe with where it is, its reading and target);
  **Change** opens it. **Add food** adds one; **Add another probe in it** puts a second probe in the same food (a
  turkey's breast and thigh), each with its own target. Slots not in use stay out of sight; a probe that's reading but
  isn't on a food yet offers **Add it**.
- A label photo's food goes straight onto a free slot (**Add**), named from the label; no slot picker.
- Controller: new **Food N name** and **Food N spot** (kept across restarts). Alerts use them ("Turkey (breast) is
  done"); the serve-together "put it on" reminder comes once per food, timed by its slowest probe, as does the Home
  Assistant package's serve plan. Voice ("when is the turkey done?") finds a food by its name.
- Fixed on both pages: a tap on a button right after typing in a field could be lost (the list redrew under it).

## [1.4.9] - 2026-11-26

- Reading a package label on the controller's own page works: every photo was refused with "Send one photo". The
  controller's JSON library holds text of up to 64 KB and a photo is 100-360 KB, so the photo is now read from the
  page's request, and put into the request to the AI provider, without it (components/standalone/ai_photo.h).

## [1.4.8] - 2026-11-25

- `sensor.smoker_community` exists from the start (0 cooks, nothing similar), even with sharing off: the package's AI
  prompts read it, and a sensor that only appeared once community averages had been fetched showed up as an unknown
  entity in checks like Spook's.

## [1.4.7] - 2026-11-25

Faster releases: the release build's longest part (the simulated-grill scenarios, ~40 min) now takes about 10.

- The failure scenarios run in three independent groups, side by side in CI (tests/e2e_scenarios.py,
  SCENARIO_GROUP=A|B|C), next to the end-to-end test and the controller page test.
- New option `test_timing_scale` (cook_assistant, test builds only, default 1): the test build runs the alert windows
  and the power-cut recovery record's save interval at a tenth, so the scenarios don't sit through real-time waits.
  Nothing changes on a real controller.
- Scenario 10 starts its own cook before the keep-warm test, so it no longer depends on the scenarios before it.

## [1.4.6] - 2026-11-24

- **AI plans in Home Assistant without the controller's check** (controller firmware older than 1.4.4, or its update
  entity renamed): keep steps are refused, since only the controller can limit the pit a keep step asks for. The
  safe "hold at the lowest pit" that replaces a plan that changed on the way now carries its unit.
- The dashboard bridge recognises the smoker controller by its model only (not by a device named "Smoker...").
- An answer from the internet longer than 64 KB is dropped whole on the controller, never kept with a piece missing.
- Docs: what "64 KB, no redirects" covers (the controller's requests, not the integration's); AI plans are loaded,
  never started; comments no longer call the event secret a barrier against Home Assistant's own users.
- New option `cook_end_after` (cook_assistant, default 20 min): how long the pit reads cold before the cook session
  ends (the test build uses 2 min).
- Tests: scenario 12 (your Start while power-cut recovery reconnects wins), scenario 13 (a keep-warm program ends with
  the cook), keep steps in Home Assistant's plan check on both routes.

## [1.4.5] - 2026-11-24

- **Plan with AI in Home Assistant works with controller 1.4.4+:** the package compared the controller's rewritten
  program (one step a line, the pit capped) with the AI's text, took the difference for tampering and loaded a safe
  hold instead of every plan. Through the controller's own check, the controller's version is now taken as it is.
- AI plans: a `turbo off until …` step after a sear goes back to the program's own pit, not the AI max pit the sear
  was given.
- A keep-warm program restored at boot no longer outlives your own Load, Start, Stop, Pause, Resume or Skip while
  power-cut recovery is still deciding.
- Tests: the whole Plan with AI script through the controller's route (integration test), the read-back rule, a
  `turbo off` step after a sear.

## [1.4.4] - 2026-11-24

Fixes for the third regression run's findings (regression/RUNS.md).

- **Keep warm after a restart:** a saved keep-warm program comes back only with a cook that power-cut recovery
  resumes; otherwise (no cook, the controller off over an hour, "Resume after a power cut" off, or the first start
  after an update) it ends, so it can't move the pit in a later cook. The "still keeping the food warm" notice now
  comes once the cook is actually resumed.
- **Power-cut recovery** treats Start during recovery as your choice too (it used to put the old step back).
- **AI plans:** a `turbo off until …` step keeps the pit it had (it was turned into a sear at the AI max pit).
- **Home Assistant's Plan with AI** loads the AI's program through the controller's own check (new controller action
  `load_ai_program`): in the controller's unit, against its AI max pit (as well as the package's), no Turbo, no links.
  With a °C controller and a US-units Home Assistant a plan could otherwise pass the package's check in the wrong unit.
- The dashboard bridge only controls the smoker controller's own entities (by device, so renamed ones still work) and
  the package's helpers, not any entity with "smoker" in its id.
- The signing environment drops setuptools once esptool is built, before the key is written.
- Docs: setting the device page PIN from Home Assistant isn't an admin-only barrier (Home Assistant users are
  trusted); the two AI max pit settings.
- Tests: scenario 10 now checks a keep program across restarts with and without "Resume after a power cut";
  scenario 11 adds `turbo off` steps and Home Assistant's AI load route; the bridge with Home Assistant's registry;
  the firmware-version switch in Plan with AI.

## [1.4.3] - 2026-11-24

Fixes for the second regression run's findings (regression/RUNS.md).

- **Alerts after a forgotten PIN:** holding BOOT to clear the device page PIN no longer clears Home Assistant's event
  secret (from 1.4.1 that silenced the controller's alerts in Home Assistant until it restarted). The integration
  also hands the secret over again by itself whenever the controller's events arrive without it or with an old one
  (a factory reset, or a reinstalled integration), so the two always pair up again.
- **Keep warm ends with the cook:** a program finished on a keep step stops when the cook session ends, instead of
  coming back after every later restart and moving the pit in the next cook.
- **Power-cut recovery** no longer brings back a program you stopped, paused, skipped or replaced while it was still
  reconnecting.
- **Turbo:** Resume turns a sear's Turbo back on; Pause and Stop turn it off even right after a restart.
- **AI plans on the controller:** taking Turbo out never leaves a step the controller can't read (a Turbo-only step
  runs at the AI max pit instead); plans with links are refused; a keep step is limited so the pit it needs stays under
  the AI max pit; the plan is checked once more before Load is offered.
- The "still keeping the food warm" notice after a restart no longer carries a Resume button that did nothing.
- Security tidying: the controller page's error replies are built safely (they could read freed memory); place-search
  results are treated as numbers only; the dashboard bridge never lets a caller swap the smoker entity for another;
  log lines no longer mention the old 15-minute PIN window.
- Release signing installs only esptool and its own dependencies, in a fresh environment, before the key is written.
- Tests: scenario 11 (Resume brings Turbo back; the AI plan check), the integration re-pairing its secret, the
  restart notice's buttons, the dashboard bridge.

## [1.4.2] - 2026-11-24

Convenience over lock-down, where the lock-down only guarded against people you already trust (docs/security.md now
sets out what's guarded firmly and what isn't).

- **Home Assistant buttons back:** *Clear the device page PIN* and *Factory reset* (still two presses within 10 s).
- **Device page PIN:** set it whenever you like (no more 15-minute window after power-on); a browser stays unlocked
  for a week instead of 12 hours.
- New docs/security.md: the threat model the regression suite's security review now uses. The hard lines stay:
  signed updates only, no firmware upload over the network, other websites refused, keys write-only, AI and outside
  data treated as data.

## [1.4.1] - 2026-11-24

Fixes from the first full regression run (26 findings from the bug and security reviews; report in regression/RUNS.md).
Update the integration and the controller together: the controller's PIN and event-secret actions changed.

- **Hold mode survives a restart:** a *Keep Food 1 warm* program (finished on its keep step) is no longer lost when the
  controller restarts or the power is cut; it goes on keeping the food and says so. A keep step restored mid-program no
  longer brings back an earlier step's pit target (which paused the program or fought the keep).
- **Turbo after a restart:** a sear's Turbo is switched off when the program comes back paused, and sent again when
  power-cut recovery resumes it; pause and stop turn it off again after a restart.
- **Power-cut recovery** counts the time spent reconnecting and turning the grill back on, so a timed step ends when it
  would have (a `for 30m` hold still restarts its count).
- **Running-away alert** keeps the 10-minute grace after a lid opening, like the other fire alerts (above the grill's
  maximum it still alerts straight away).
- **AI programs can't use Turbo** (the fan flat out goes past the AI max pit): the package's plan check refuses it and
  the controller leaves it out of an AI's plan, with a note.
- **Notification buttons:** a button's one-time code works only for the buttons that notification carried (a charcoal
  alert's code can't start a program).
- **Local only:** no update check leaves the home network (the start-up check and checks from Home Assistant go
  nowhere); requests already waiting are dropped when it's turned on; the integration counts a controller it hasn't
  seen since Home Assistant started as local only; the "Home Assistant can't be reached" notice isn't sent when no
  direct route can work.
- **Device page PIN:** with a PIN set, the 15-minute setup window after a power-on closes straight away (anyone on the
  Wi-Fi could otherwise reach the controller without a key; to add it to Home Assistant later, clear the PIN with the
  BOOT button first). The address that last unlocked the page is never held by a flood of wrong guesses from others.
- **Home Assistant users:** setting the device page PIN and replacing the event secret now need the Smoker
  integration's secret, so a non-admin can't do either through the controller's raw actions; the *Clear the device
  page PIN* and *Factory reset* buttons are no longer offered to Home Assistant (BOOT button, device page, or *Smoker:
  Set the device page PIN* as an admin). Holding BOOT for 10 s also forgets the event secret, so a reinstalled
  integration can pair again. The controller's raw events (which carry the secret) are kept out of the recorder.
- **AI on the controller:** pages without the PIN can ask 5 questions a day (of the 40); an answer that used your
  journal notes is shown to unlocked pages only; the provider's own error text is never shown or logged (it can quote
  part of the key).
- **Watchdog:** a second restart in a row waits for 2 hours of Wi-Fi down and a third for 6 hours (the old 6-hour
  spacing was lost at each restart). The update guard no longer rolls back a firmware that safe mode has confirmed.
- **Serve-by time** is read in Home Assistant's time zone by the package (the reminders could fire at the wrong time
  when the system's zone differed).
- **Grill photo:** the controller's page loads it only from a host on the home network.
- **Sharing:** automatic sharing waits a random 0-6 hours more, and the docs say plainly that the service sees your IP
  address and the upload time (never in the record).
- **Release signing:** the firmware is compiled with a throwaway key and signed afterwards in a job of its own, so the
  real key never meets the compile's third-party build code.
- Docs: plain HTTP and the lockout exception for the device page; comments that said keys need a PIN without one.
- Regression suite: scenario 10 (a sear and a keep program across a restart), new unit and template checks.

## [1.4.0] - 2026-11-24

- **Power-cut recovery** (*Resume after a power cut*, on by default): after a cut during a cook of up to an hour, the
  controller reconnects, sends the pit and food targets again, carries on with the program (a timed step counts the
  time the power was off) and tells you what happened. It turns the grill back on only with proof of a short cut: a
  measured outage under an hour, a power-loss restart of the controller, and the grill back with its settings reset (a
  grill turned off with its own button keeps them and stays off). Otherwise it alerts you to check the fire and food.
- **Fire alerts:** *Pit temperature running away* (well over target and climbing, or far over and not coming down; quiet
  during a Turbo sear and for 10 minutes after a target change), *Charcoal may be stuck in the chute* (the pit falling
  with plenty of charcoal left by the estimate) and *The fire may be dying*; a lid opening no longer counts towards any
  of them for 10 minutes.
- **Connectivity watchdog:** one *Connectivity* line (grill, Wi-Fi, Home Assistant, internet); notices when Home
  Assistant goes away during a cook and when the controller comes back after being offline; a Wi-Fi that worked and
  then stays stuck restarts the controller (never during a cook, at most 3 times in a row).
- **Local only (no internet)**, off by default: no internet connections at all (weather, AI, ntfy, Pushover, Telegram,
  sharing, update checks, the internet clock). Alerts then reach you only through Home Assistant; the integration and
  the package honour it too.
- **Automatic rollback:** a new firmware that crashes or hangs in its first 15 minutes, or can't stay on the Wi-Fi for
  10, goes back to the previous version (never mid-cook); automatic updates then skip that version.
- **Hold mode:** `keep food1 150` moves the pit to keep a food at a temperature. **Turbo in programs:** `turbo on` /
  `turbo off` (switched off when a program is paused or stopped). New presets: steak reverse sear (rare to
  medium-well, seared at 700 °F with Turbo), burgers, keep Food 1 warm.
- **Pit report:** *Pit stability* (how often the pit was within 10 °F of target, average off, peak, dip) and *Last lid
  opening* (what it cost in finish time), kept with each cook in the journal.
- **Cook section:** *Cook program*, *Plan* and *What's cooking* are now one section: what's cooking (scan the package or
  pick the cut and weight), build the cook (with AI, or stage by stage: the AI's plan opens as stages to tweak) and
  when (serve by, light the grill by, **ready together**: when each food goes on, with a reminder for each). The *Pit &
  program* section is gone: the header shows the lid, the program and how steady the pit is.
- **Cook replay** (Journal: scrub through a cook's curves with its events: lid, wrap, stall, top-ups, program steps;
  compare with another cook) and a **cook picture** to share.
- Fixed: a food target the grill lost when it restarted now goes back to it during a cook.
## [1.3.4] - 2026-11-24

- **Fixed (1.3.3 got it wrong): a step's notify written after its conditions is sent when they're met.**
  `pit 275 until food1 >= 165 notify "Wrap with sauce"` now reminds you when Food 1 reaches 165°F (the stall), not
  when the step starts. The AI planners (on the controller and in Home Assistant) are told both forms, and to give
  each food its own condition. The step editor shows such a program as text (it still runs as written).
## [1.3.3] - 2026-11-24

- **Fixed: "Plan with AI" said "The AI's program couldn't be read (unexpected 'notify' at end of step)".** The AI
  put a step's reminder after its condition (`pit 275 until food1 >= 165 notify "Wrap with sauce"`); the controller
  and both step editors now take a notification there too.
## [1.3.2] - 2026-11-24

- **Credits:** the README now credits everyone whose published work this project used (cg980app for the protocol,
  the Char-Griller app for the Turbo and power commands, govee-ble for the H5198 format, mantellian's controller and
  HeaterMeter for the future design, Open-Meteo for weather), and says that no code was copied. THIRD_PARTY.md lists
  each source, its licence and what was used.
- The controller's page credits Open-Meteo, with a link, where it shows where the weather comes from (CC BY 4.0).
## [1.3.1] - 2026-11-24

- **Fixed: the temperature chart's time labels ran together on a phone** (both dashboards). The hour step now
  depends on the chart's width.
## [1.3.0] - 2026-11-24

- **The documentation now separates what's built from what's future.** Today the project is a bridge: an ESP32-S3
  board that talks to the grill's own controller and has no probes or wiring of its own. A controller of its own
  (driving the fan, probes wired into it, a display) is future work: see *Features: today and in the future*
  (docs/features.md) and the design notes (docs/design.md).
- **Removed: the optional wired-probes add-on** (an ADS1115 board on the controller, *Wired probe 1-4*). It needed
  hardware the project doesn't make yet; probes wired to the controller are now part of the future plans. The probes
  plugged into the grill's own controller (*Grill probe 1/2*) and the pit probe are unchanged. A food slot that was
  set to a wired probe goes back to its default source.
## [1.2.1] - 2026-11-24

- **Automatic updates on the Home Assistant dashboard:** the Smoker dashboard (Setup → Controller) now has the
  *Automatic updates* switch, next to the controller's firmware status. No firmware change.
## [1.2.0] - 2026-11-23

- **Automatic updates (optional, off by default):** turn on *Automatic updates* (Home Assistant: the controller's
  configuration; the controller's page: Setup → This controller). The controller then installs a new release by
  itself, but only when it has been idle for an hour: the grill isn't connected, no cook is active and no program is
  running or paused. It never updates in the middle of a cook. A cook that loses the grill counts as active until the
  pit has read cold for 20 minutes, so a dropped link doesn't start an update. Like any update, it must be signed with
  the project's key and newer than what's running.
- **"Controller updated" notification** after the controller starts on a new version, however it was updated.
## [1.1.0] - 2026-11-23

- **Signed firmware updates:**
  - Released firmware is now signed with the project's key, which is kept in GitHub and used only by the release
    build.
  - A controller running 1.1.0 or later only installs updates signed with that key, and never an older version
    (downgrade protection). Someone who took over the download site or the release pipeline couldn't push their own
    firmware to controllers.
  - The first update to 1.1.0 installs as usual. Flashing over USB from the web installer still always works (no
    eFuses are burned).
  - Builds of branches and pull requests are signed with a throwaway key and never published.

## [1.0.1] - 2026-11-23

- **Fixed: the controller's page couldn't plan a cook, log charcoal, edit the journal, share or send a test
  notification in 1.0.0** (it answered "not found"). A missing pair of braces in the request routing caused it, and
  the firmware build now fails on that kind of mistake.
- **Set the device-page PIN from Home Assistant at any time:** *Smoker: Set the device page PIN* (admin only; leave
  it empty to clear the PIN). It only works once Home Assistant has adopted the controller. A *Device page PIN*
  diagnostic shows "set" or "not set".
- **Factory reset**, for selling or giving away a controller. It erases everything stored on it: Wi-Fi, keys, PIN,
  settings, journal and history. Three ways:
  - two presses within 10 s, from Home Assistant or the controller's page (Setup → This controller);
  - holding the BOOT button for 30 s (10-29 s still just clears the PIN).

  See "Before you sell or give away your controller" in the docs.
- **Open Pitmaster:** an oversized upload is now refused before it's read.

## [1.0.0] - 2026-11-23

**The first major release.** A controller for the Char-Griller Gravity 980 that works with Home Assistant or on its
own, through two full security audits, with documentation for other owners.

- **Everything the Char-Griller app does, confirmed on a 980:**
  - pit and food targets;
  - **Turbo**;
  - **turning the grill on and off**, which always takes two presses within 10 s;
  - a **timer**;
  - live temperatures and the chart.

  On top of that: cook programs (with a simple form for common cooks), finish-time predictions, charcoal tracking,
  the AI pitmaster, planning and a cook journal. **Basic** mode shows the app's essentials; **Advanced** shows
  everything.
- **Removed:**
  - **Boost** (Turbo is the real thing);
  - the developer tools used to find the Turbo and power commands (command tests and the app-capture mode).

  If a controller was boosting when it updates, it puts the grill's real target back once.
- **The device-page PIN is optional:**
  - With no PIN set, nothing is locked.
  - With a PIN set, it locks changes only: the grill, programs, settings, keys, sharing, the journal and updates.
  - Using the AI (advice, Plan with AI, reading labels) works without unlocking.
  - The journal's private notes aren't given to the AI for a question asked from a locked page.
  - "Load as program" and setting a food slot from a label act only on the plan or labels the page is showing.
  - The PIN card is now at the bottom of Setup.
- **Quieter:** normal logging only. *Raw status frame* and *Log raw grill data* stay for troubleshooting (the "Grill
  data" issue form) and are off by default.
- **Licence:** MIT, with the firmware binary under GPLv3 because it includes ESPHome; see THIRD_PARTY.md.

## [0.2.51] - 2026-11-23

**Security release from a second full audit, plus documentation for other owners.**

**The controller**
- **Other websites can't use your browser to control or read the controller.** Every change needs the page's own
  `X-Smoker` header, requests from other origins (including "null") are refused, reads too, and so are their
  preflights. Scripts that POST to the controller must now send `X-Smoker: 1`.
- **Before Home Assistant adopts the controller:**
  - The keyless setup window opens only after a power-on, not after a crash or restart. It closes once a page PIN is
    set.
  - Home Assistant's *Clear the device page PIN* button does nothing until the API has its key.
- **A look-alike grill can no longer replace the remembered one or get the Wi-Fi password.** Only *Forget the grill*
  changes which grill is remembered. The real grill takes the link back as soon as it's heard.
- **Sessions keep their real expiry across restarts and are pruned on time.** Timers no longer come back when the
  clock wraps after about 49 days.
- **Wrong PINs:** the global limit now holds only the clients making wrong guesses.
- **The grill photo** loads only from Home Assistant's photo address.
- **AI max pit** (400°F by default) now applies to programs the controller's own AI writes.
- **Firmware updates on the controller's page**, for owners without Home Assistant, with a two-tap confirm.
- **Sharing to Open Pitmaster** is paced (one cook a minute) and retries when the service is busy.
- **New:** a *Program (as parsed)* sensor, and an event secret that Home Assistant uses to recognise the controller.

**Home Assistant**
- **The AI-plan temperature check can no longer be bypassed** with text glued to a quote. The controller's program
  is checked again after loading, and refused if it differs.
- **Text the AI reads can't break out of its "data" wrapper.** This covers notes, labels, community data, state,
  history and cook summaries. AI tips and reviews come without links.
- **Controller events must come from the controller.** They must be fired inside Home Assistant (not by a webhook or
  a user), name the smoker, and carry its secret once the controller has one.
- **Voice:** a pit change of more than 50°F needs "confirm smoker temperature". Confirmations must come from the same
  device and person.
- **Notification codes:** used once, even when two presses arrive together, and kept out of the history.
- **Photos:** only JPEG, PNG and WebP up to 24 MP.
- **The integration's page** no longer loads web fonts.
- **Install the Smoker package:**
  - It now needs your phone's notify action.
  - It never overwrites an older package you edited.
  - A *package not installed* repair appears until it's done.
- **AI prompts** use your units, not always °F and mph.

**Releases and Open Pitmaster**
- **Separate caches:** the published firmware and the tests never share a build cache.
- **Pinned installs:** Python installs for the firmware build are pinned by hash.
- **The web installer and update manifest** change only when a release is published.
- **The privacy check:**
  - It also looks at every added line in the pushed commits, at images carrying location or editing data, and at
    every commit's email.
  - Its private word list is used only on the default branch.
- **HACS** now installs the attested `smoker-integration.zip` from the release.
- **Open Pitmaster:**
  - A real global daily upload cap, one stored upload a minute per client (IPv6 by /64), and deletion keys that don't
    expire.
  - Averages are published from 5 cooks, with the outliers trimmed.

**Docs:** what you need, the install order, the 15-minute rule, updating and logs without Home Assistant, Basic and
Advanced, Turbo, on/off, licences (MIT, with the firmware binary under GPLv3; see THIRD_PARTY.md), and issue forms.

## [0.2.50] - 2026-11-23

- **Turbo works**, confirmed on a 980: the grill's turbo flag follows within 3 s.
  - It's in the top card of both dashboards (Basic and Advanced).
  - Boost moves to Advanced only.
- **Turn the grill on or off from the dashboards, with a safety net:**
  - Nothing happens on one tap. The first tap arms it, and the button turns red and says "Tap again to turn
    off/on". A second tap within 10 s does it.
  - The controller itself enforces the two presses, so a single press from Home Assistant, an automation or the
    page does nothing.
  - Confirmed on a 980: power off is `FF 04 0F FF`, as the app sends. Power on is `FF 04 1F FF`, which the app never
    sends; it works while the grill is in standby with its Bluetooth awake.
  - New entities: *Turn the grill on*, *Turn the grill off* (buttons), *Grill on* (the grill's on flag), and
    *Grill power* (what's armed).

## [0.2.49] - 2026-11-23

- **Turbo and Turn the grill off, as the Char-Griller app sends them**, found in the app's own code (v2.0.8).
  - Both are command 0x04, whose value holds four flags: F leaves a flag alone, 0 or 1 sets it.
  - Turbo on is `FF 04 FF 1F`, turbo off is `FF 04 FF 0F`, and power off is `FF 04 0F FF`.
  - New entities: *Turbo* (switch; its state is the grill's own turbo flag) and *Turn the grill off* (button).
  - Not yet confirmed on a grill.
- **Command 0x05 shows a pairing code on the grill's display.** It doesn't silence the alarm. The app sends the code
  as hex digits (`FF 05 46 55` shows 4655) and asks you to type it in.
- **Capture mode is out of the released firmware.** It's now a developer config, `firmware/dev-capture.yaml`, which
  CI still checks.
- **Command tests accept 0x04, one flag at a time** (like `0FFF` or `FF1F`), for checking these on a real grill.

## [0.2.48] - 2026-11-23

- **Basic and Advanced mode** (both dashboards; the switch sits above the section bar, and each browser remembers
  its choice):
  - **Basic is what the Char-Griller app does:** the pit's temperature and target, food probes with their temperature
    and target, a timer, Boost (for turbo), the fan, lid and turbo state, the temperature chart, and Setup.
  - **Advanced is everything:** programs, AI, charcoal, planning, the journal, estimates and more.
  - A browser that hasn't used the page before starts in Basic. One that has starts in Advanced.
  - The mode only changes the page: alerts, programs and Boost run either way.
- **A timer, like the app's:** type the minutes and press Start. You get a notification when it's done.
  - It's kept by the controller, so it works without Home Assistant (it doesn't survive a restart).
  - New entities: *Timer* and *Timer remaining*.
- **A *Fan on* chip** on the controller's page.
- **Find the app's commands** (Setup, and a config switch *Capture the app's commands*): for 10 minutes the controller
  poses as the grill so the Char-Griller app connects to it, and lists every byte the app sends. Switch the grill off,
  turn capture on, connect the app to *Gravity980-XXXX* and press Power and Turbo: that's how their commands will be found.
  Nothing is ever sent to the grill, and a Wi-Fi password the app sends isn't kept (docs/protocol.md).

## [0.2.47] - 2026-11-23

**Security release: the fixes from a full audit.** It looked for anything that would let someone else control the
grill, the controller or Home Assistant, or use one to get into another.

**The controller**
- **First 15 minutes only:** until Home Assistant adopts the controller (and sets its encryption key), it accepts a new
  connection only for 15 minutes after power-on. The same goes for its setup hotspot and Bluetooth Wi-Fi setup.
  - Bluetooth Wi-Fi setup also needs a short press of the BOOT button.
  - The setup hotspot no longer comes back once the controller has joined your Wi-Fi.
- **The first device-page PIN:** it can be set only within 15 minutes of powering on, or of holding BOOT for 10 s.
  **No PIN yet? Unplug the controller and plug it back in, then set one.**
- **Wrong PINs:** they now lock out only the device that sent them. A global limit stays as a backstop, and empty
  PINs aren't counted.
- **ntfy:**
  - Changing the ntfy server clears the topic; enter it again.
  - The server must be a public https name. **A self-hosted ntfy on a LAN-only name no longer works.**
  - Redirects are never followed.
- **Requests addressed to another hostname** (DNS rebinding) are refused, reads included. Logs no longer stream to
  the page.
- **Before you unlock:** the AI plan, advice and the serve-by time are hidden.
- **Removed:** `?classic` and the web fonts. The page loads nothing from other sites.

**The grill link**
- **Grill Wi-Fi setup:** the password goes only to the grill the controller already knows.
  - That means one remembered before the last restart, or for 10+ minutes, or `bluetooth: mac_address`.
  - It must also be sending status and have a strong signal.
  - The page shows which device got it.
- **Look-alike grills:**
  - Only a "Gravity980-" device can take over from the remembered grill, and only after 10 minutes of silence.
  - A new grill is remembered only after 2 minutes of good data.
- **The address the grill reports:** used only right after a Wi-Fi setup, and only if it's on the controller's own
  network.
- **Wi-Fi and Bluetooth disagree** for 30 s: Wi-Fi is dropped.
- **Limits and checks:**
  - Scan results only during a scan, capped.
  - Test commands can't send setpoints.
  - TCP reads capped per loop.
- **Govee H5198:** impossible jumps are ignored, and a thermometer is remembered only after a steady minute.
- **Community averages** that don't look like Open Pitmaster's own are dropped before they reach the AI.

**Home Assistant**
- **Notification buttons:** they carry a one-time code. A forged button event from another phone or a webhook does
  nothing. **Buttons on notifications sent before this update won't work.**
- **AI plans:** checked before loading.
  - Pit or hold above *Smoker AI max pit* (400°F) is refused, and so are links or anything that isn't a program.
  - The notification shows the program itself.
  - Your notes, scanned labels and community data go to the AI marked as data, shortened.
- **ESPHome events:** smoker events are accepted only from the smoker controller.
  - Cook summaries are checked field by field.
  - Notification buttons can't be injected through a tag.
- **Label photos:** stripped of location (EXIF) before saving or sending to the AI. One scan at a time per user, with
  a size cap.
- **Grill photo:**
  - Only an administrator can upload it.
  - It's served at an unguessable address that changes with each upload.
  - Huge images are refused.
- **Voice:** "start a cook" now asks you to confirm ("confirm smoker start").
- **Smaller fixes:**
  - Calendar notifications show the event name without links.
  - Sharing a declined cook needs an administrator.
  - The page passes data through data- attributes, not inline handlers.

**Releases**
- **The publishing job:** the published firmware is built in a job with ESPHome only; the test tools run separately,
  pinned.
- **Attestations:** made in their own default-branch job. Releases are attested before they're published, and never
  cancelled midway.
- **Privacy check:** it runs the default branch's copy of itself.
- **The web installer** loads nothing from other sites and has a strict CSP.

## [0.2.46] - 2026-11-23

- **Boost (both dashboards, next to the pit target), standing in for the panel's turbo button:**
  - Tested on a real 980: no remote command turns turbo on (fan speed 0x06 with eight values, and ids 0x07-0x1F).
  - So Boost raises the grill's pit target by 100°F (at most 700°F), which runs the fan hard. It puts the target back
    when the pit reaches it, after 15 minutes, when you press *Stop boost*, or after a restart.
  - The pit target still shows your real target throughout, and a running cook program isn't disturbed.
  - Changing the target (here, on the panel or by the program) ends the boost and keeps the new target.
  - New entities: *Boost* (switch) and *Boost status*.
- A *Turbo (panel)* chip shows when turbo is on at the grill.

## [0.2.45] - 2026-11-23

- **Protocol research tools (off by default), to look for a remote turbo command:**
  - A *Command tests* switch (in configuration). It turns itself off after 30 minutes.
  - An action, `test_command` (command id, value), that sends one `FF <id> <hi> <lo>` command to the grill.
    It only works while the switch is on, sends at most one command every 15 s, and never sends 0x01, 0x04 or 0x05.
  - A *Command test* sensor showing what was sent or why it was refused.
- Confirmed on a real Gravity 980: the panel's turbo button sets byte 15 bit 4 of the status frame, and nothing else
  changes.

## [0.2.44] - 2026-11-23

- **Set the pit target from the top of the page** (both dashboards): − and + buttons, or type a temperature and press
  Set (or Enter). The buttons are greyed out while the app can't control the grill.
- **The section bar goes where you click:**
  - The chip you click is the one highlighted. It used to highlight the next section when the one you chose was short
    (Chart highlighted Journal).
  - Sections near the end of the page now scroll right up to the bar.
- **Keys stay out of the code:** the release check now also catches Telegram bot tokens, alongside Google, Claude and
  OpenAI keys. A test confirms the controller never sends a stored AI key back and never writes it to its log.

## [0.2.43] - 2026-11-23

- **The calendar event's end is the serve-by time:** block out the whole cook in your calendar (say a 12-hour
  "Brisket cook") and the smoker plans to have it ready when the event ends. An event that has already started still
  counts until it ends; all-day events are ignored. The notification shows the event's start and end.

## [0.2.42] - 2026-11-23

- **No more "unknown entity" warnings for a calendar or to-do list you haven't chosen** (Spook/Repairs flagged
  `calendar.your_calendar`). The package now names the calendar in a template, so an unchosen calendar is simply skipped,
  and only adds charcoal and maintenance jobs to the to-do list when that list exists.

## [0.2.41] - 2026-11-23

- **A simple way to set up a cook** (both dashboards, in *Edit the program*):
  - Pick what's cooking and the form fills in a typical cook: smoke at one temperature until the meat reaches a
    temperature, wrap (butcher paper, foil or not at all), then finish at another temperature until it's done, then
    keep it warm or turn the grill off.
  - Built in: pork shoulder, brisket, ribs (3-2-1 by time, or to temperature), whole chicken, chicken pieces, turkey,
    reverse-sear steak and roast (smoke low, then sear hot), salmon, sausages and pork loin. Change any number.
  - You get a notification when it's time to wrap (or unwrap the ribs, or sear).
  - *Load this cook* writes an ordinary program; *Advanced: edit the steps* opens the step editor on it.
  - Choosing one of the controller's presets still shows its steps.

## [0.2.40] - 2026-11-23

- **The temperature graph shows the plan beside the actual:**
  - When a cook's first sound prediction comes in, the controller records the predicted food temperature curve as
    the cook's plan (the new *Food N plan* entities).
  - Both dashboards draw it dotted next to the real temperature, running on into the future.
  - Each food card says how far ahead or behind plan you are ("40 min behind plan").
- **Plan with AI shows its result on the page** (Home Assistant's Smoker page):
  - The button says *Planning…* while the AI works.
  - Then the Plan card shows the AI's explanation, the program the controller loaded and a *Start the program*
    button, or why the controller refused it.
  - It used to go only to a phone notification.

## [0.2.39] - 2026-11-23

Ten new features:
1. **More notification buttons:** "Pulled it" alerts also offer *Not yet: hold it warm*; charcoal alerts offer *I
   topped it up*. Alerts sent straight to your phone (ntfy, Pushover, Telegram) open the controller's page at the
   right section when tapped.
2. **The fire may be dying:** a warning before "Fire may be out", when the fan has been blowing for 8 of the last 10
   minutes and the pit is still 10°F under target and falling. It says to top up if the charcoal estimate is low, and
   otherwise to check the chute and the ash.
3. **This cook vs your best:** during a cook, the Temperatures section compares your food probe with your
   best-rated earlier cook of the same cut. It says how far ahead or behind you are at the same point.
4. **Serve time from your calendar:** an event in the next two days with "BBQ", "brisket", "smoker", "ribs"... in
   its title sets the serve-by time, unless you've set one by hand. Choose the calendar with the action
   `smoker.install_package` (field *Calendar*).
5. **The controller remembers your thermometer and grill:**
   - The Govee H5198 is pinned once found, so a neighbour's isn't picked up. *Forget the thermometer* clears it.
   - The grill's Bluetooth address is remembered across restarts. Another device now has to wait a minute after
     your grill was last heard (not 10 s) before it can take over, and *Forget the grill* clears it.
   - The grill can change address when it's switched off and on, so the controller can't lock it to one address
     outright.
6. **Charcoal stock and cost:**
   - Set the bag size and price (Setup → Supplies and maintenance). Charcoal burned comes off the stock, and
     *Bought a bag* adds one.
   - The Charcoal card shows the kg, cost and kg/h of your last cook.
   - Below one bag, "Charcoal for the smoker" goes on your to-do list.
7. **One-page cook summary:** *Summary* on a journal entry shows the cut, timings, stall, pit, outside temperature,
   rating, notes and its temperature chart. You can print it, save it as a PDF or share it.
8. **Open Pitmaster has a public page:** https://api.open-pitmaster.workers.dev/ shows the shared averages by cut,
   weight, pit and weather.
9. **More voice commands:** "the brisket is wrapped", "push dinner back an hour" (or "bring it forward"), "when
   should I light the grill".
10. **Maintenance reminders:** burn hours count while a cook is on. The ash pan (12 h), grease tray (30 h), and
    gasket and fan (100 h) send a reminder and go on your to-do list. Mark each done on the Setup page.

`smoker.install_package` takes two new optional fields: *Calendar* and *To-do list* (default `todo.shopping_list`).

## [0.2.38] - 2026-11-23

Fixes from a second independent review:
- **Security: the controller's buttons and settings needed the PIN only for some kinds of request.** ESPHome also
  carries out actions sent as a plain link (GET), so any website you visited could press "Clear the device page
  PIN", change the pit target or start an update. Those now need the PIN too, and are refused from other websites.
  Requests that don't name the controller (its IP address or `.local` name) are refused, which stops a website
  pretending to be it (DNS rebinding).
- **Crash fix:** big pieces of data (a label photo, AI answers, the chart's history) now use the controller's 8 MB
  of PSRAM instead of the small internal memory Wi-Fi and Bluetooth need. A label photo could have restarted it.
  Large uploads need a PIN to be set.
- **The grill's hostname is looked up on a task of its own:** a slow or failing lookup (a few seconds) could have
  tripped the main loop's watchdog and restarted the controller.
- **Programs:** one too long to save whole is refused (it used to resume cut short after a restart); an AI notify
  text with a quote in it no longer breaks *Load as program*; a paused program no longer rewrites the flash every
  5 minutes.
- **Setup page:** tapping its title no longer folds it away; leaving it through another section doesn't leave an
  extra step in the browser's history; focus moves with it (keyboard and screen readers); on Home Assistant's page
  the Setup cards were inside the Setup heading, and the section bar always highlighted Setup.
- **Smaller:** the PIN panel behaves as a proper dialog (Escape, Tab stays inside, focus returns); "in Setup" hints
  open Setup; dark mode's highlighted buttons are readable; the grill's Bluetooth address is still picked up after 25
  days unseen; fuel values that aren't numbers are ignored; the AI model name is checked on every path.
- **Home Assistant:** after the integration is reloaded its journal and community sensors come back; *Remove my shared
  cooks* also removes a cook whose upload reply was lost; the automatic package update only reloads automations while
  Home Assistant is starting (a reload at run time would stop your other running automations).
- Note on the package fingerprint added in 0.2.37: a package installed before 0.2.37 had no fingerprint, so if you'd
  edited it by hand, that one update replaced it (the old file is kept as a backup next to it).

## [0.2.37] - 2026-11-23

**Setup has a page of its own** on both dashboards: the section bar's Setup button opens it, with *Back to the cook*
(the phone's back gesture works too). The main page is just the cook. On the controller's page, a change while it's
locked asks for the PIN right there instead of sending you to Setup.

Fixes from two independent reviews of the whole project:
- **Security:**
  - The controller no longer accepts firmware uploads from the local network (anyone on the Wi-Fi could have
    flashed it and skipped the PIN). Updates come from the signed release only. Building it yourself in the ESPHome
    dashboard: add a password-protected OTA (docs/install.md).
  - Other websites can't send changes to the controller (cross-site requests are refused).
  - Big uploads only from an unlocked page; journal notes are only shown to an unlocked page; keys are never in the
    HTTP client's logs.
- **PIN:** a controller up for more than 25 days would have refused every PIN ("too many wrong PINs"). Changing the
  PIN hashes it once less, and the hashing pauses regularly so it never holds anything else up.
- **Reliability:** the AI questions read the cook's state on the right task; a request that can't start still
  reports back (the page used to wait forever); no Wi-Fi reconnect during a cook; the last two timer wrap-rounds
  fixed; an idle controller no longer writes to flash every 5 minutes.
- **Home Assistant:**
  - The automatic package update never overwrites a package you've edited (you get a notification instead).
  - The AI advisor stays off after a restart if you turned it off (it used to switch itself back on).
  - Open Pitmaster: one upload per cook (a star then a tag could upload two, one of them impossible to remove);
    turning sharing back on doesn't share the cooks from while it was off; automatic sharing waits 10 minutes
    after your last change so your feedback goes together.
  - The grill photo is stored without its location data. A switched-off controller isn't reloaded every half hour.
- **Releases:** the privacy check now has to pass before anything is published.

## [0.2.36] - 2026-11-23

- **Plan with AI on the controller makes programs the grill can run.** The AI is told the pit's range again (it
  had planned a 150°F keep-warm hold, which the controller refused, keeping the old program). Any step outside
  the range is now moved into it before you see the program, with a note saying what changed. **Load as program**
  says whether the controller took it, rather than always "loaded".
- **The controller's page loads without a white flash or jumping:** its colours apply before the script runs,
  and the starting layout no longer changes once the controller answers (Setup starts folded, the chart open, the
  Right now strip stays).
- **AI:** the default Gemini model is `gemini-flash-lite-latest`.

## [0.2.35] - 2026-11-23

- **Fix: the controller restarted itself after a short drop in Home Assistant's connection** (from 0.2.32). The
  "restart once after an hour without Home Assistant" timer could misread a few milliseconds as hours. The same
  slip could also fetch the weather, record the chart, check the shared averages or ask the AI one extra time.

## [0.2.34] - 2026-11-23

- **Fix: the controller restarted when its page was used, and kept asking for the PIN.** Since 0.2.31 the controller
  crashed ("exception/panic") when you entered the PIN or used its page, and each restart forgot that your browser
  was unlocked. (The 0.2.31 update failing to stick was the same crash, not the memory at boot that 0.2.33 blamed.)
  - The page's requests now run on a task of their own, on the controller's second processor core: the web server's
    task has too little room, and checking a PIN takes a second or two that must never stall the controller's main
    work.
  - The PIN has its own lock, so the main loop never waits on it.
- **Unlocking survives a restart:** unlocked browsers are saved on the controller, so an update or a restart no
  longer locks them out.

Running without Home Assistant, part 4:
- **Get started** on the controller's page: a checklist for a controller used on its own: PIN, find the grill,
  alerts on your phone (ntfy in one tap: a random topic, shown once to subscribe), time zone and weather, and the AI
  (optional). It hides once done or dismissed; `?start` shows it again.
- **The firmware is split** into `base.yaml` (everything that works without Home Assistant) and
  `home-assistant.yaml` (the API, Home Assistant's clock, weather and thermometers, the Bluetooth proxy, the events).
  `core.yaml` includes both, so the prebuilt firmware and existing ESPHome dashboard builds behave as before.
  - A build with no Home Assistant at all (`tests/configs/no-ha.yaml`) is checked on every release.
- docs/standalone.md: getting started without Home Assistant.
- docs/install.md: the ESPHome dashboard recipe lists the `standalone` component (it was missing).

## [0.2.33] - 2026-11-23

- **Fix: the controller's update to 0.2.31/0.2.32 didn't stick.** The new firmware started a second background task
  for the AI at boot, taking internal memory that Bluetooth and Wi-Fi need. The controller restarted and fell back to
  the old firmware. The AI's task now starts only when an AI question is first asked.
- **New diagnostics:** *Last restart reason* and *Free memory*, so a crash or low memory shows in Home Assistant.
- **One layout for both dashboards** (Home Assistant's Smoker page and the controller's own page):
  - the same sections in the same order: planning first while nothing's cooking, the cook first during one;
  - every section folds from its heading, and each browser remembers what you folded;
  - Setup folds to a one-line summary once it's set up; the journal folds during a cook;
  - the cook program editor stays folded once a program is loaded ("Edit the program" opens it);
  - cards fill their row, and the "Right now" tiles no longer leave a grey gap;
  - the controller's page gains the "Right now" strip, and Charcoal and Plan are separate sections, as in
    Home Assistant. Plan with AI and What's cooking sit in Plan.

## [0.2.32] - 2026-11-23

- **Home Assistant reconnects to a controller it has lost.** Home Assistant's link to the controller can get stuck:
  the controller keeps running (its page answers) while everything in Home Assistant shows unavailable.
  - The integration now checks every minute. After 3 minutes like that, if the controller's page answers, it
    reloads the connection. If the page doesn't answer either, it tries once after 15 minutes.
  - The controller helps from its side: once Home Assistant has used it, 10 minutes without Home Assistant makes it
    reconnect its Wi-Fi (every 30 minutes while it lasts). After an hour it restarts once, never during a cook, and
    not again until Home Assistant is back. A controller used without Home Assistant is left alone.
- **The AI only works on a cook.** It asks nothing unless a cook is underway or planned (a serve-by time within the
  next two days), on the controller and in Home Assistant:
  - the AI pitmaster's *Ask now* is greyed out on an idle grill;
  - the plan refresh no longer fires when you edit a probe's cut with nothing on;
  - Plan with AI and label reading are still there when you're planning.
  - The controller also caps AI questions at 40 a day, so a fault can't run up a bill.

## [0.2.31] - 2026-11-23

Running without Home Assistant, part 3: the AI on the controller, with your own key (docs/standalone.md).
- **Providers:** Google Gemini, Anthropic Claude or OpenAI (Setup → AI). The key is write-only, like the
  notification keys; **Test the key** checks it. The model can be changed (defaults: gemini-2.5-flash,
  claude-opus-5-5, gpt-4.1-mini).
- **AI pitmaster:** a second opinion on the live cook (pit, probes, weather, this grill's past cooks, your journal and
  the Open Pitmaster averages), on request or every 30 minutes during a cook (off unless turned on).
- **Plan with AI:** describe the cook; it suggests when to light up and the steps, and writes a cook program you can
  load with one tap.
- **What's cooking:** take or choose a photo of the package label; it reads the cut and weight, and sets them on a
  Food slot.
- AI calls run in their own lane, so a slow answer never holds up a notification.
- Fix: the controller page's "Send them" menu (where notifications go) now saves.

## [0.2.30] - 2026-11-23

The controller's page, tidied (it was all over the place on a wide screen):
- **Cards fill their row:** a lone card no longer sits narrow next to empty space. The pit and program share a row
  (the program wider); Charcoal and the Plan sit side by side; the journal is beside its Open Pitmaster card.
- **Setup in three pairs:** Grill connection (link, probe sources), Phone and weather (notifications, weather and
  time), This controller (PIN, controller details).
- **Smaller fixes:** the link status reads as a sentence; the empty chart is compact; drop-downs fit their cards; the
  notes box fills its row on a phone.

## [0.2.29] - 2026-11-23

Running without Home Assistant, part 2: the controller's own page catches up (docs/standalone.md).
- **Temperatures chart** (3/6/12/24 h): the pit, the pit target and every food probe, recorded on the controller.
- **Charcoal log** from the controller's page (started at, it's at, topped up, added, finished with).
- **Plan:** serve-by time and rest. *Light the grill by* comes from the controller's estimate, with a notification
  when it's time.
- **Cook journal** on the controller: the last 24 cooks, with stars, "How was it?" tags, notes and removal.
- **Open Pitmaster from the controller:** opt-in anonymous sharing (asks per cook, or automatic once rated),
  removal with keys kept on the controller, anonymised download, and the shared averages shown in the Plan card.

## [0.2.28] - 2026-11-23

- The integration has its own icon in Home Assistant (Settings → Devices & services, and wherever the integration is
  listed): the Smoker mark, shipped in `custom_components/smoker/brand/`.
- The favicon is redrawn: a balanced flame centred on the tile (the old one leaned and sat off-centre). It's the same
  on the dashboard, the controller's page and the web installer.

## [0.2.27] - 2026-11-23

Running without Home Assistant, part 1 (docs/standalone.md):
- **A PIN for the device page.** Once set, every change through the page needs it; readings stay open.
  - PBKDF2-SHA256 (20,000 rounds, salted).
  - Lockout after 5 wrong PINs, then 12-hour sessions per browser.
  - Forgotten: hold BOOT for 10 s, or "Clear the device page PIN" in Home Assistant.
- **Notifications straight to your phone** through ntfy, Pushover or Telegram. Automatic (via Home Assistant when
  it's there, direct when it isn't), Home Assistant only, direct only, or both. Critical alarms always go direct too.
  Keys are write-only on the controller; a test button checks them. The old "ntfy topic" setting moves into the key
  store automatically.
- **Weather on the controller:** set your area on the device page and it fetches the conditions and the 24-hour
  forecast from Open-Meteo (no account). This feeds the predictions; it wins over Home Assistant's weather while set.
- **Internet time** alongside Home Assistant's. The device page sends your phone's time zone (offsets and
  daylight-saving rules).
- New diagnostic sensor *Outdoor temperature*.

## [0.2.26] - 2026-11-23

- Sharing is now **Open Pitmaster**: the service is at `api.open-pitmaster.workers.dev`, and the dataset, the service's
  code and the format live in their own repository (github.com/Legal-Copy7045/open-pitmaster). This repo keeps the
  integration.
- **"How was it?"** on every journal entry: juicy, tender, dry, tough, undercooked, just right, overcooked, great or
  soft bark, smoke, fat rendered or not. Stored with the cook, given to the AI pitmaster with your notes and stars,
  and part of a shared record.
- Sharing waits for feedback: a cook is offered once it's rated or tagged, or 12 h after it ended. Automatic sharing
  covers only cooks that end after it was turned on.
- The averages include what cooks said ("juicy 60%") and the average stars.

## [0.2.25] - 2026-11-23

- **Share cooks, anonymously, if you want to** (Setup → Share cooks; **off unless you turn it on**). Finished cooks
  can go into an open dataset (CC0) that improves everyone's predictions and AI advice. Only rounded numbers are
  shared: cut, weight, pit, stall, total time, outside temperature band, season and rating. Never dates, place, notes,
  photos or names, and no id that links two cooks. The journal asks after each cook and shows exactly what's sent;
  *Share automatically* skips the question; *Remove my shared cooks* deletes them; *Download my cooks (anonymised)*
  lets you look first. Details: docs/sharing.md.
- **Community averages for everyone** (sharing or not): typical times by cut, weight, pit and weather from all shared
  cooks, as `sensor.smoker_community`, included in the AI pitmaster's prompts.
- New in the repo: the receiving service (`sharing/worker`, a Cloudflare Worker) and the nightly dataset build
  (`community-data` branch).

## [0.2.24] - 2026-11-22

Dashboard order, reviewed (the phone page is about 1,000 px shorter):
- During a cook: Now · Food · Pit & program · Charcoal · Chart · **AI pitmaster** · Plan · Journal · Setup. With
  nothing cooking, **Plan the next cook comes first** (the section bar follows).
- Food times are shown once (the picture's Coming up and the Food cards), no longer also as Right now tiles; Right now
  keeps charcoal, cook time and outside, with no empty tile.
- The AI's finish estimate and its recommendations are together in one AI pitmaster section, below the chart, instead
  of the recommendations sitting above the food.
- The program editor folds away while a program runs (Edit the program opens it); open while idle.
- Learning moved to the Cook journal; Setup no longer repeats the grill link (Controller) or the grill's Wi-Fi (now a
  note under its signal).

## [0.2.23] - 2026-11-22

- When the grill is on Wi-Fi **and** Bluetooth, both pages say so at the top ("Grill connected · Wi-Fi + Bluetooth",
  both icons; Bluetooth stands by if Wi-Fi drops), and in the Connection card and on the grill picture. New sensors
  *Grill on Wi-Fi* and *Grill on Bluetooth* report each link on its own; Grill link status says "Connected over Wi-Fi
  and Bluetooth".

## [0.2.22] - 2026-11-22

- Fix: *What's cooking → Read the labels* failed with "No entity_id provided and no preferred entity set" when Home
  Assistant has no default AI task (Settings → AI). It now picks the AI itself: the one the Smoker package was installed
  with, else Home Assistant's default, else any AI task that can read photos, and says plainly if there's none.
- *What's cooking* has separate **Take a photo** and **Choose photos** buttons (the single picker opened the camera
  even though it said "Choose files"). Photos from both add up (up to 6), show as thumbnails you can remove, then
  **Read the labels**.
- Error messages wrap instead of running off the screen, sit above the phone's home bar, and stay 10 s (tap to close).

## [0.2.21] - 2026-11-22

- **Signal strength to the grill.** New *Grill Bluetooth signal* (the controller's link to the grill, read every 30 s;
  while not connected, how strongly its advertisements arrive) and *Grill Wi-Fi signal* (the grill's own Wi-Fi, as the
  grill reports it; **Check** asks it). Both pages show them in the Connection card in dBm with a word (strong, good,
  weak, very weak); the status strip warns about a weak Bluetooth link.
- **Fix: finding a grill that was just switched on.** While it starts up the grill can advertise as "BLEWIFI APP"
  instead of "Gravity980-…"; the controller only knew the second name. It now also recognises "BLEWIFI APP" and the
  grill's service (0xAAAA) in the advertisement.

## [0.2.20] - 2026-11-22

- Release numbers on show: a new *Release* sensor on the controller; the dashboard's Diagnostics shows the controller
  and integration releases (and the footer), the device page shows its release.
- The Wi-Fi signal is labelled for what it is: the controller's own connection to your router, not the grill's (it
  reads even with the grill off). Diagnostics also shows the link status in words, uptime as days/hours and the
  ESPHome version it was built with.

## [0.2.19] - 2026-11-22

- **The package now updates itself with the integration.** After a HACS update, a package that
  `smoker.install_package` installed is brought up to date on start-up (same phone, AI task and weather; the previous
  file kept as a backup, last three) and reloaded, so there's no second restart. A "Smoker package" notification says
  when it happened. A package copied in by hand is left alone.

## [0.2.18] - 2026-11-22

- **The integration installs the Home Assistant package for you**: action `smoker.install_package` (admin) writes
  `/config/packages/smoker.yaml` from the copy bundled with the integration, filled in with your phone, AI task and
  weather. Run it again after an update to bring the package up to date (your choices are kept; the old file is kept
  as a backup). Restart Home Assistant afterwards.

## [0.2.17] - 2026-11-22

- Fix: without the Smoker package for Home Assistant installed, the AI pitmaster switch said "not allowed: .toggle".
  The AI, planning, serve-by, rest timer, recommendations and Home Assistant probe picks now say they need the
  package (with a link to how to add it) instead of offering controls with nothing behind them.

## [0.2.16] - 2026-11-22

- **The bridge recovers from a lost grill link by itself, and says what it's doing.** New *Grill link status*
  (shown on both pages when the grill isn't connected): connected, looking for the grill, connecting, reconnecting and
  why the last link ended. Recovery steps, in order:
  - a Bluetooth link with no status is dropped and made again;
  - a connection attempt stuck for 45 s is cancelled, or Bluetooth is restarted if it can't be;
  - the grill in range but no link for 3 min: Bluetooth is restarted;
  - still none 5 min later: the bridge restarts itself (at most 3 times in a row; a running program comes back paused
    and the grill holds its own pit target meanwhile);
  - no Bluetooth advertisements from anything for 5 min (scanner stuck): Bluetooth is restarted.
  - Turning *Bridge enabled* off (for the grill's own app) stops all of this.
- Wi-Fi drops were already retried every 10 s; their reason now shows in the status too.

## [0.2.15] - 2026-11-22

- **Fix: the bridge now finds a grill that is switched on after it.** A grill that has only just started can accept the
  Bluetooth connection before it's ready (no services yet, or no status), and the bridge used to sit on that dead link
  until it was rebooted. Now it drops a link that hasn't delivered status within 20 s (or whose status stops) and
  connects again, and if the grill comes back on a different Bluetooth address it follows it by name.

## [0.2.14] - 2026-11-22

- Grill photo uploads are shrunk in the browser first: 960 px across (the page never shows it wider than 640 px), WebP
  (keeps transparency) or JPEG, so a phone photo goes from several MB to around 100 kB.

## [0.2.13] - 2026-11-22

- **Upload your grill photo from the dashboard** (Setup → Grill photo; on a phone, camera or library): the integration
  stores it and serves it to both dashboards and the controller's own page, which all pin the live readings on it.
  No more saving files into Home Assistant's `www` folder (that still works). Replace or remove it there too.
- **Fix:** "All good" no longer shows next to "Grill not connected".

## [0.2.12] - 2026-11-22

- **Branding, revisited:** the mark is redrawn on exact geometry (the smoker centred on its tile, the flame centred in
  the barrel, no smoke wisp); every line icon is centred on its box; icons sit centred with their text in the section
  bars and headings. `tools/brand_sync.py` keeps the pages in step with `brand/` (checked in CI).

## [0.2.11] - 2026-11-22

- **Branding:** an original mark (a gravity smoker with an ember flame), favicon and app icons (`brand/`), and a set of
  line icons used across the dashboard, the controller's own page and the installer (section bar, headings, status
  strip). See [brand/README.md](brand/README.md).

## [0.2.10] - 2026-11-22

- The Smoker page can also live in the **home-dashboards** project (one copy, owned here: see
  [docs/home-dashboards.md](docs/home-dashboards.md)): its section bar sits under that project's site bar, and it works
  without the Smoker integration's API (journal and package scans say they need it; the grill photo is found at
  `/local/smoker/grill.*` directly and passed on to the controller).

## [0.2.9] - 2026-11-22

- **Cook program step editor** on the dashboard and the controller's own page: each stage is "Set pit to N° until …"
  (probe reaches / drops to, pit reaches, probe done, time in step, clock time, stall start/end; "held for" minutes;
  several conditions = "or"), with a notification per stage; add, remove and reorder stages; presets load into it;
  the program text is still there ("Edit as text").
- **Set up the grill's Wi-Fi over Bluetooth** (what the Char-Griller app does): *Join saved network* (the app sends
  this on every connect; the controller didn't), *Scan*, and a new network and password from the controller's own
  page. The password goes to the controller only (never to Home Assistant) and isn't stored.
- **Control over Bluetooth** is confirmed working on a Gravity 980: no longer marked experimental (the switch is now
  named "Control over Bluetooth"; the old "(experimental)" entity can be deleted in Home Assistant).

## [0.2.8] - 2026-11-22

- The controller's own page shows **your grill photo** too: new *Grill photo URL* setting, filled in automatically by
  the Smoker dashboard when it finds the photo in Home Assistant (`/config/www/smoker/grill.png`). Unreachable or
  empty: the drawing.
- **Fix:** "Running cold/hot" only during a cook (it showed with the grill idle).
- **Fix:** the hopper's "no level" label no longer runs into the ash box; the status strip's explanation sits on its
  own line on phones.

## [0.2.7] - 2026-11-22

- **Restart** button for the controller (device page in Home Assistant, the dashboard's Setup → Controller, and the
  controller's own page; the last two ask for a second tap). Settings and learned cooks are kept.

## [0.2.6] - 2026-11-22

### Firmware
- **The controller's own web page** (`http://gravity980.local`) in the home-dashboards look, replacing ESPHome's stock
  page: a status strip first (connected, controlling, anything wrong), the grill with live readings, food, pit target
  and program, charcoal, and setup (Bluetooth control, bridge, grill IP and Wi-Fi report, probe sources). Built into
  the firmware: works without Home Assistant or the internet. The stock page is at `/?classic`.

### Home Assistant dashboard
- Rebuilt in the home-dashboards layout: a status strip first, the grill (your own photo from
  `/config/www/smoker/grill.png`, or a drawing) with each reading where it is on the grill, a sticky section bar, and
  sections that follow the grill: food, pit & program, charcoal, then chart, plan, journal and setup.
- Food cards lead with temperature, finish, target, pull and rest; the rest folds away (and stays open while it
  updates). A Setup section gathers the connection, probe sources and controller details.

## [0.2.5] - 2026-11-22

- **Grill Wi-Fi** diagnostic entity: what the grill reports about its own Wi-Fi over Bluetooth (network, IP, signal,
  status code), to find out why it won't join.
- With *Grill IP address* empty, the bridge uses the IP the grill reports for the Wi-Fi link.
- Docs: a "still won't join" table in first-run.

## [0.2.4] - 2026-11-22

- **Control over Bluetooth** is on by default: the app controls the grill over Bluetooth when its Wi-Fi isn't
  connected (it often won't join UniFi networks). Still experimental until a cook confirms the grill takes it.
- Dashboard: the pit card shows how the app reaches the grill (Wi-Fi, Bluetooth, or read-only and why), with the
  Bluetooth control switch.
- Docs: UniFi/mesh settings that stop the grill joining Wi-Fi.

## [0.2.3] - 2026-11-22

### Firmware
- **Control over Bluetooth (experimental)** switch (device page, Configuration, off by default): pit and food target
  changes over Bluetooth when the grill's Wi-Fi isn't available. Not yet confirmed on a 980; every write is checked
  against what the grill reports back. See [first run](docs/first-run.md#control-over-bluetooth).

## [0.2.2] - 2026-11-22

### Firmware
- **Fix:** the H5198 reader used the wrong broadcast format (from a community decoder) and would never have read a
  real unit. It now follows Home Assistant's own Govee decoder (govee-ble), checked against a real H5198's
  broadcasts: recognised by its service id, all packet variants, unplugged probes. Each probe's alarm on the
  thermometer is available too (*H5198 probe N alarm*).
- Optional **wired probes**: up to four NTC meat probes on the controller itself through an ADS1115
  (`firmware/wired-probes.yaml`); every slot can pick *Wired probe 1-4*. They work without Home Assistant, like the
  grill's probes and the H5198 read directly.
- Food 3-6 default to the *Home Assistant* source. A thermometer's own alarm (H5198 direct, or the matching Home
  Assistant alarm entity) becomes the slot's target when it's changed there; nothing is written back to it.

### Home Assistant
- Pick each slot's Home Assistant thermometer from a list on the dashboard (*Probe sources*). Slots 3-6 default to
  the Govee H5198's probes 1-4 (`sensor.meat_thermometer_temperature_probe_N`).
- A Govee probe reporting exactly 0 °C (unplugged) counts as no reading; the probe's alarm becomes the slot target.

## [0.2.1] - 2026-11-22

Second review round, and **Experimental** labels on estimates that need history
([what's experimental](docs/features-0.2.md#whats-experimental)).

### Firmware
- **Fix:** the controller no longer reboots after 15 minutes without Home Assistant or Wi-Fi (it kept cooking and
  alerting through ntfy, then restarted and lost the cook's estimates).
- **Fix:** probe targets: quick changes no longer bounce back, a target the idle grill ignored is re-sent, targets set
  on the grill's panel are taken as they are (the slot range is now the grill's), and two slots on the same grill
  probe don't overwrite each other. The charcoal gauge ignores a warm but unlit grill.
- The H5198 reader only picks a device once it has sent real probe readings.
- **Experimental** labels: finish times (until 3 similar cooks), pull-at (until 2 measured rests) and the charcoal
  gauge (until about one logged cook) say so in their estimate basis and alerts until there's enough history; new
  *Charcoal estimate basis* entity.

### Home Assistant
- Dashboard: an **Experimental** chip on estimates without enough history yet, the AI estimate and
  recommendations, and H5198 readings ([what's experimental](docs/features-0.2.md#whats-experimental)).
- Voice finish-time answers say when the estimate is still experimental.
- Package scan photos are kept in `media/smoker_scans`; only the integration's own files there are tidied up.
- Weather entity lines are marked **EDIT** in the package.

### Docs
- ESPHome dashboard snippet includes `govee_h5198` and needs ESPHome 2026.11 or newer; which USB port to use; adding
  the device by hand when it isn't discovered; `.local` names on phones.

## [0.2.0] - 2026-11-22

Five new features ([docs/features-0.2.md](docs/features-0.2.md)) and selectable food probes.

**Upgrading from 0.1.x:** the grill's probes are now *Grill probe 1/2*; Food 1 and Food 2 read them by default, so
nothing changes unless you used the Govee helpers: set those slots (Food 3-6) to *Home Assistant* or use the H5198
directly (below). Cook programs use `food3`…`food6` instead of `govee1`…`govee4`. Learned cook history is kept.

### Firmware
- Six food slots (Food 1-6), each reading a grill probe, a **Govee H5198 read directly over Bluetooth** (new
  `govee_h5198` component, no Home Assistant needed) or any temperature entity in Home Assistant, chosen per slot
  with *Food N probe*. A slot's target stays in step with the grill's own probe target.
- Charcoal fuel gauge: start level, checks, top-ups (to a level, or an amount added) and the end level; burn rate
  learned per fuel type; level, hours left, empty time, low-fuel and "won't last" alerts.
- Forecast-aware predictions: the hourly forecast from Home Assistant adjusts the expected pit temperature ahead.
- Rest coach: recommended pull temperature from learned carryover, "pulled" switch per probe, ready-to-slice time and
  alert; carryover and cooling are saved with each cook.
- **Fix:** pulling the meat at the recommended pull temperature (below the target) records the cook, ends "until
  done" program steps, and no longer writes the rest result into an older cook.
- **Fix:** cook history saved by 0.1.x is converted, not discarded.
- **Fix:** the "pulled" switch always shows whether a rest is running; the "time to pull" alert doesn't repeat after
  a restart; the fuel gauge doesn't learn from stretches that span hours with the grill cold; "running low" and
  "won't last" alerts no longer replace each other; forecast adjustments age with the forecast.
- **Fix:** a slot's target is no longer overwritten by the grill's old probe target at boot or reconnect (the slot's
  target is pushed to the grill instead; changes made on the grill's panel still come through, and are saved).
- **Fix:** grill link drop-outs: the fuel gauge keeps burning at the last rate for 15 minutes and doesn't learn from a
  longer gap; switching a slot's source just after a finish keeps the cook; marking "pulled" twice doesn't
  overwrite the measured rest.
- Food targets, slice-at and pull-at are temperature entities, so Home Assistant shows them in its own unit.

### Home Assistant
- Cook journal (Smoker integration): every finished cook with ratings, notes and curve comparison.
- "What's cooking": photos of package barcodes/labels read by the AI; assign items to probes to set protein and
  weight.
- Voice: ask for finish times, pit temperature, charcoal; set the pit; log the hopper; start presets; mark pulled.
- AI advisor and planner use journal ratings/notes and scanned packages; forecast sent to the controller.
- Dashboard: *Probe sources* picks each slot's thermometer (and the Home Assistant entity); the probe card shows it.
- Helpers *Smoker external probe 1-6 entity* replace the Govee helpers; °C sources are converted.
- **Fix:** voice no longer takes over "the grill is off", asks which probe when it's ambiguous, answers the stall
  question for the food you name, uses the pit's own range (°C too), and understands "half a hopper".
- **Fix:** photo uploads are size-limited while reading; scanned item ids are checked (they ended up in the page);
  bad weights and ratings return a message instead of an error; photo names can't collide; unused scan photos are
  tidied up.
- **Fix:** the finished-cook summary no longer fails for cooks without a stall (poultry, sausage, fish) or without a
  pit average, so the rest timer and the AI review run; package photo thumbnails load; the AI plan isn't refreshed
  every time the controller reconnects; notification buttons use the pit's own range and unit.

## [0.1.1] - 2026-11-22

Fixes from the third test-and-review round.

### Firmware
- **Fix:** a cook is still recorded when the food target is lowered while the food is done.
- **Fix:** pausing a program and then losing a probe reading no longer counts the pause twice.
- **Fix:** 700 °F is reachable as a pit target; settings storage no longer grows memory per save, and detects
  corrupted or old-format data.
- API encryption (Home Assistant sets the key when you add the device); firmware can no longer be uploaded from
  the device's web page; Bluetooth Wi-Fi setup uses `improv_ble`.
- Govee probes come from Home Assistant helpers (no firmware change needed to map them).

### Home Assistant
- Govee probe mapping helpers; every line to edit is marked.
- Dashboard: long programs clear the edit box once loaded.

### Docs
- Use the board's native USB port for the Wi-Fi step; turn **Bridge enabled** off while using the Char-Griller
  app; finding the grill's IP; set a food target for a first cook; start the cook on the grill's panel.

## [0.1.0] - 2026-11-22

First release: the bridge to the stock Gravity 980 controller.

### Firmware
- Connects to the stock controller over Wi-Fi (TCP 3333) and Bluetooth LE (status notifications); uses whichever is
  delivering data. Pit and food-probe temperatures and targets, lid, fan, alarm. Pit and probe targets can be set
  (over Wi-Fi; only while the grill is cooking).
- Only the three setpoint commands are ever sent; the timer/power/silence commands known to crash the stock
  controller's Wi-Fi are not implemented.
- Cook assistant: learning cook-time prediction per probe (history of up to 40 cooks on the device, weather-aware),
  stall detection, cook programs with presets, alerts, cook-complete events.
- Bluetooth proxy (active), Govee H5198 probes as extra food probes.
- Over-the-air updates from GitHub Pages; Improv Wi-Fi setup; ntfy for critical alarms.

### Home Assistant
- Smoker dashboard integration (sidebar page).
- Package: actionable notifications, AI cook planner / advisor / review, ready-by planner, rest timer.
