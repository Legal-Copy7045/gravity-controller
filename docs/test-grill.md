# Test grill: try everything without the real grill

The Smoker integration (1.15.0+) can play the grill. Home Assistant then runs a simulated Char-Griller Gravity 980
stock controller, the controller connects to it instead of the real grill, and you can try the controller, the smoker
box and Home Assistant (alerts, programs, the AI advisor, the page) on a cold grill: a brisket stall in a few minutes,
a fire going out, the lid opening, the connection dropping.

It's the same simulation the project's own tests use (`tools/fake_grill.py`): the grill's 16-byte status every second,
the grill's 4-byte commands, a pit that follows its target with some lag and food that warms with a stall.

## Use it

1. **Turn the real grill off** (or at least out of reach of the controller's Bluetooth). While the real grill is on
   Bluetooth, the controller compares the two links, sees that they disagree and drops the test grill after 30 s.
2. On the Smoker page: **Setup › Maintenance › Test grill › Start the test grill** (Advanced). This switches on
   **Smoker test grill** and points the controller at it: the controller's **Grill IP address** is recorded and set to
   Home Assistant's own address on the home network. Within a few seconds the page shows "Grill connected" and the
   test grill's card appears at the top of the page.
3. Try things on the card:
   - **Speed**: 1×, 10×, 30× or 60× (simulated minutes per real minute). A 12-hour brisket takes 12 minutes at 60×.
   - **Scenarios**: *Brisket with a stall* (225 °F, food 1 stalls for hours in the 150s, done after about 15 simulated
     hours), *Hot and fast* (two small pieces at 325 °F, done in about 1.5 h), *Fire goes out mid-cook* (250 °F, the
     fire dies 15 minutes in). A scenario sets its own speed; change it afterwards if you like.
   - **Hold the pit at** a temperature (a runaway, a dip), **Food now** (jump a probe to a temperature).
   - **Lid open**, **Out of charcoal** (the pit falls slowly), **Fire out** (it falls quickly), **Silent** (connected
     but no readings), **Drop the connection** (the controller reconnects by itself), **Start over**.
   - The last commands the controller sent (target changes, turbo, power) are listed, as the grill received them.
4. **Stop the test grill** (or switch **Smoker test grill** off). The controller's Grill IP address is put back to what
   it was (empty = the grill's own reported address) and it reconnects to the real grill.

The same controls are the admin-only action `smoker.test_grill` (Developer tools › Actions), e.g.

```yaml
action: smoker.test_grill
data: {action: start, point: true, minutes: 60, scenario: brisket}
```

## What's kept apart

- **The journal and sharing.** While the test grill is on, and for 15 minutes after, a finished cook is a *test
  cook*: shown on the test grill's card, never added to the Home Assistant journal, its replay or its "how was it",
  never shared with Open Pitmaster, and the next cook's scanned packages stay in the draft.
- **Notifications** from the Smoker package say **"TEST:"** at the start of the title, and none is sent as critical
  (no alarm through Do Not Disturb for a simulated grill). They are still sent, so you can check they arrive and that
  their buttons work. (The package's notify script reads `switch.smoker_test_grill`; update the package with the
  integration, as usual.)
- **What the controller itself records: it can't tell.** The controller only sees a grill on the other end. A test
  cook that it counts as finished goes into **its own cook history** (which also tunes its grill heat factor and its
  finish-time estimates), and its own notifications (ntfy, Pushover, Telegram, set on its page) don't say "TEST:".
  To keep its history clean, stop a test before a food reaches its target, or turn its own notifications off for the
  test. **Clear cook history** on the controller clears all of its history, real cooks too.
- The smoker box and the display read the controller (or Home Assistant): they show the test grill's readings like
  real ones. The **Smoker Companion** needs nothing: it reads the grill through its paired garage controller, so it
  follows the test grill as soon as the controller does (its own Grill IP address is ignored, and left alone). A
  Smoker Box has its own grill link, so its Grill IP address is pointed too. The page's card and the "TEST:" notifications are the reminders.

## Cautions

- **The controller really is pointed elsewhere** while the test runs: it is not watching the real grill. Don't run a
  test during a real cook.
- The test grill **turns itself off after 3 hours** (choose 5 to 720 minutes with `minutes:`), when Home Assistant
  stops, and when the integration is removed or reloaded. It is never on after a restart.
- If Home Assistant restarts in the middle of a test, the controller's address is put back as soon as it's connected
  again (a notification says so until then). An address someone changed by hand during the test is left alone.
- Home Assistant needs to know its address on the home network (Settings › System › Network). It listens on port 3333
  (the grill's own port) on that address only.

## Security

- Listens only while switched on, only on Home Assistant's home-network address, port 3333; it speaks only the 980's
  protocol (anything else closes the connection), talks to one controller at a time from a private (home-network)
  address, and makes no connections of its own: it can never send anything to the real grill.
- Every control is admin-only: the `smoker.test_grill` action, and the switch and the button refuse a user who isn't
  an admin.
- It changes only the smoker units' **Grill IP address** (never another device's), and only to Home Assistant's own
  address and back.

See [security.md](security.md).
