// Host tests for the smoker display's helpers (firmware/display/smoker_display.h): the pit history it keeps, its
// graph and numbers, and the text it makes from Home Assistant's states. `make -C tests` runs them.
#include <cstdio>
#include <string>

#include "../firmware/display/smoker_display.h"

using namespace smoker_display;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    checks++;                                                          \
    if (!(cond)) {                                                     \
      failures++;                                                      \
      std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
    }                                                                  \
  } while (0)
#define EQ(a, b)                                                                                   \
  do {                                                                                             \
    checks++;                                                                                      \
    auto _a = (a);                                                                                 \
    auto _b = (b);                                                                                 \
    if (!(_a == _b)) {                                                                             \
      failures++;                                                                                  \
      std::printf("  FAIL %s:%d: %s == %s, got [%s]\n", __FILE__, __LINE__, #a, #b, std::string(_a).c_str()); \
    }                                                                                              \
  } while (0)

static void text_helpers() {
  EQ(temp(249.4f), "249\xC2\xB0");
  EQ(temp(NAN), "--");
  EQ(duration(372), "6 h 12 min");
  EQ(duration(45), "45 min");
  EQ(duration(120), "2 h");
  EQ(duration(NAN), "");
  EQ(clock(14, 47, false), "2:47 PM");
  EQ(clock(0, 5, false), "12:05 AM");
  EQ(clock(12, 0, false), "12:00 PM");
  EQ(clock(14, 47, true), "14:47");
  EQ(finish("18:40 (18:05-19:25)", false), "~6:40 PM");
  EQ(finish_range("18:40 (18:05-19:25)", false), "6:05 PM - 7:25 PM");
  EQ(finish("in 2 h 5 min", false), "in 2 h 5 min");
  EQ(finish("--", false), "");
  EQ(finish_range("in 2 h", false), "");
  EQ(finish("unavailable", false), "");
  EQ(program_name("name: Brisket; pit 250 until food1 >= 165"), "Brisket");
  EQ(program_name("name: \"Pork shoulder\" ; pit 250"), "Pork shoulder");
  EQ(program_name("pit 250 until after 3h"), "");
  EQ(food_line("Stall", 0.4f, false), "In the stall");
  EQ(food_line("Warming", 9.2f, false), "Climbing 9\xC2\xB0/h");
  EQ(food_line("Waiting (no probe)", NAN, false), "Waiting");
  EQ(food_line("Resting", NAN, true), "Pulled - resting");
  CHECK(blank("unknown") && blank("unavailable") && blank("--") && blank("") && !blank("Brisket"));
}

static void alerts() {
  auto a = parse_alert("2 14:47\nFire may be out\nPit has dropped to 188 (target 250).");
  CHECK(a.valid);
  CHECK(a.priority == 2);
  EQ(a.when, "14:47");
  EQ(a.title, "Fire may be out");
  EQ(a.message, "Pit has dropped to 188 (target 250).");
  auto b = parse_alert("1\nBrisket is done\nBrisket reached 203.");
  CHECK(b.valid && b.priority == 1);
  EQ(b.when, "");
  CHECK(!parse_alert("").valid);
  CHECK(!parse_alert("unknown").valid);
  CHECK(!parse_alert("1 10:00\n\nno title").valid);
  // From 1.9.0 the head carries the alert's tag (the phone's copy has it too): with or without the time.
  auto c = parse_alert("1 18:02 fuel_short\nCharcoal won't last\nTop it up.");
  EQ(c.when, "18:02");
  EQ(c.tag, "fuel_short");
  CHECK(fuel_tag(c.tag) && fuel_tag("fuel") && !fuel_tag("lid") && !fuel_tag("fire_dying"));
  auto d = parse_alert("2 lid\nLid open\nThe lid has been open.");
  EQ(d.when, "");
  EQ(d.tag, "lid");
  EQ(parse_alert("1 10:00 Bad-Tag!\nT\nM").tag, "");  // only a-z, 0-9 and _ count as a tag
}

static void alarm_and_screen() {
  // Every alert rings at once; urgent ones every 15 s for 10 minutes; others once more after a minute.
  CHECK(ring_now(1, 0, 4000000000u, 0) && ring_now(2, 0, 4000000000u, 0));
  CHECK(!ring_now(2, 10000, 10000, 1) && ring_now(2, 16000, 15000, 1) && !ring_now(2, 600000, 20000, 9));
  CHECK(!ring_now(1, 30000, 30000, 1) && ring_now(1, 60000, 60000, 1) && !ring_now(1, 120000, 60000, 2));
  // Brightness: full in use or with an alert, a quarter after a minute, off after 5 minutes without a cook.
  CHECK(screen_level(1000, false, false, 80) == 80);
  CHECK(screen_level(61000, true, false, 80) == 20);
  CHECK(screen_level(400000, true, false, 80) == 20);
  CHECK(screen_level(400000, false, false, 80) == 0);
  CHECK(screen_level(400000, false, true, 80) == 80);
  CHECK(screen_level(70000, true, false, 10) == 5);
  CHECK(night_hour(23) && night_hour(5) && !night_hour(6) && !night_hour(21));
  EQ(countdown(725), "12:05");
  EQ(countdown(3725), "1:02:05");
  EQ(countdown(-3), "0:00");
  EQ(countdown(NAN), "");
  CHECK(iso_epoch("1970-01-01T00:00:00+00:00") == 0);
  CHECK(iso_epoch("2026-12-17T18:40:05+00:00") == 1797532805LL);
  CHECK(iso_epoch("2026-12-17T13:40:05.123456-05:00") == 1797532805LL);
  CHECK(iso_epoch("2026-12-17T18:40:05Z") == 1797532805LL);
  CHECK(iso_epoch("unknown") == -1 && iso_epoch("2026-13-01T00:00:00") == -1);
  EQ(food_line("No probe", NAN, false), "No food assigned");
}

static void history() {
  PitHistory h(30, 3600);
  // Samples closer than the step are skipped; NaN readings never count.
  CHECK(h.add(0, 200, 250));
  CHECK(!h.add(10, 201, 250));
  CHECK(!h.add(60, NAN, 250));
  CHECK(h.add(30, 210, 250));
  // Only the last hour is kept (dropped in batches, so allow the slack).
  PitHistory k(30, 3600);
  for (uint32_t t = 0; t <= 4 * 3600; t += 30) k.add(t, 250, 250);
  CHECK(k.samples().front().t + 3600 + 64 * 30 >= 4 * 3600);
  CHECK(k.size() <= 3600 / 30 + 66);

  // An hour at 240-260 around a 250 target, with a lid opening down to 200.
  PitHistory p(30, 24 * 3600);
  for (uint32_t t = 0; t < 3600; t += 30) {
    float v = 250 + ((t / 30) % 2 ? 6 : -6);
    if (t >= 1800 && t < 1890) v = 200;
    p.add(t, v, t < 600 ? 225 : 250);
  }
  auto st = p.stats(0, 3600, 10);
  CHECK(st.valid);
  CHECK(st.low == 200 && st.high == 256);
  CHECK(st.within > 60 && st.within < 95);  // the lid and the first 10 minutes (target 225) are outside
  auto step = p.stats(0, 3600, 10, true);   // since the target went to 250
  CHECK(step.valid && step.within > st.within);
  CHECK(!p.stats(5000, 6000, 10).valid);

  // The scale covers the readings and the target, on a 25° grid with an even number of steps.
  auto sc = p.scale(0, 3600, 25);
  CHECK(sc.lo <= 200 && sc.hi >= 256);
  CHECK(int(sc.lo) % 25 == 0 && int(sc.hi) % 25 == 0);
  CHECK(int((sc.hi - sc.lo) / 25) % 2 == 0);
  auto empty = PitHistory().scale(0, 10, 25);
  CHECK(empty.hi > empty.lo);

  // The pit line: inside the box, left to right, no more points than asked for.
  int16_t xs[64], ys[64];
  int n = p.plot(0, 3600, 408, 150, sc, false, xs, ys, 60);
  CHECK(n > 10 && n <= 60);
  bool inside = true, ordered = true;
  for (int i = 0; i < n; i++) {
    inside = inside && xs[i] >= 0 && xs[i] <= 407 && ys[i] >= 0 && ys[i] <= 149;
    if (i) ordered = ordered && xs[i] >= xs[i - 1];
  }
  CHECK(inside && ordered);
  // The target line steps once (225 -> 250): start, across, up, to now = 4 points, ending at the right edge.
  int m = p.plot(0, 3600, 408, 150, sc, true, xs, ys, 64);
  CHECK(m == 4);
  CHECK(xs[m - 1] == 407);
  CHECK(ys[0] > ys[m - 1]);  // 225 is lower on the screen than 250
  CHECK(p.plot(100, 100, 408, 150, sc, false, xs, ys, 60) == 0);

  // millis() wraps after 49.7 days: the clock carries on, and history keeps recording (and restarts if time goes back).
  Uptime up;
  CHECK(up.seconds(4294960000u) == 4294960u);
  CHECK(up.seconds(5000u) == uint32_t((4294967296ull + 5000) / 1000));
  PitHistory w;
  CHECK(w.add(4294900, 250, 250));
  CHECK(w.add(4294960, 250, 250));
  int kept = 0;
  for (uint32_t s = 4294990; s < 4294990 + 3600; s += 5) kept += w.add(s, 250, 250);
  CHECK(kept >= 110);
  CHECK(w.add(100, 240, 250) && w.size() == 1);  // a clock that went backwards starts the history again
}

static void foods() {
  auto use = foods_in_use({NAN, 150, NAN, 120, 130, NAN}, {"", "", "Ribs", "", "", ""});
  CHECK(use.size() == 3 && use[0] == 1 && use[1] == 2 && use[2] == 3);
  CHECK(foods_in_use({NAN, NAN}, {"unknown", "unavailable"}).empty());
}

static void units() {
  auto ha = unit_pair("");
  CHECK(!ha.local && !ha.companion && !lone_companion(""));
  auto lone = unit_pair("cn");
  CHECK(lone.local && lone.companion && lone.pair == 'n' && lone_companion("cn"));
  auto via = unit_pair("cfGarage controller");
  CHECK(via.companion && via.pair == 'f' && !lone_companion("cfGarage controller"));
  EQ(paired_unit(via), "the garage controller");
  EQ(paired_unit(unit_pair("cp")), "the garage controller");
  EQ(paired_unit(unit_pair("boShed unit")), "Shed unit");
  CHECK(!lone_companion("bn") && !unit_pair("bn").companion);
  CHECK(unit_pair("cx").pair == 'n' && !unit_pair("xn").local);
  EQ(screen_text("Works through Garage controller \xC2\xB7 connected \xC2\xB7 it holds the grill"),
     "Works through Garage controller - connected - it holds the grill");
  EQ(screen_text("Setup \xE2\x80\xBA Second unit"), "Setup > Second unit");
  EQ(screen_text("Pairing with \xE2\x80\xA6"), "Pairing with ...");
}

// Section names as regression/run.py reads them (stage core): a name line, then any "  FAIL" lines under it.
static void section(const char *name, void (*fn)()) {
  std::printf("display: %s\n", name);
  fn();
}

int main() {
  section("text from Home Assistant's states", text_helpers);
  section("alerts", alerts);
  section("alarm, brightness and timers", alarm_and_screen);
  section("pit history, graph and numbers", history);
  section("which foods the main screen shows", foods);
  section("Smoker Box and Smoker Companion wording", units);
  std::printf("  %d display checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
