// Host tests for the bridge's status light (firmware/status_light.h): which state wins, the alarm alerts, the night
// window, the colours and how they move. `make -C tests` runs them.
#include <cstdio>
#include <string>

#include "../firmware/status_light.h"

using namespace status_light;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    checks++;                                                          \
    if (!(cond)) {                                                     \
      failures++;                                                      \
      std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
    }                                                                  \
  } while (0)

static Inputs fine() {
  Inputs in;
  in.wifi = true;
  in.grill = true;
  return in;
}

static void priorities() {
  CHECK(pick(fine()) == Mode::OK);
  Inputs in = fine();
  in.grill = false;
  CHECK(pick(in) == Mode::NO_GRILL);
  in.wifi = false;
  CHECK(pick(in) == Mode::NO_WIFI);  // no Wi-Fi wins over no grill
  in.grill = true;
  CHECK(pick(in) == Mode::NO_WIFI);  // (a grill on Bluetooth while the Wi-Fi is down: still amber)
  in.pairing = true;
  CHECK(pick(in) == Mode::BUSY);
  in.pairing = false, in.updating = true;
  CHECK(pick(in) == Mode::BUSY);
  in.alarm = true;
  CHECK(pick(in) == Mode::ALARM);  // the alarm wins over everything
  // Off is off, alarm or not.
  in.enabled = false;
  CHECK(pick(in) == Mode::OFF);
  // At night: dark, except an alarm.
  in = fine();
  in.night = true;
  CHECK(pick(in) == Mode::OFF);
  in.pairing = true, in.wifi = false;
  CHECK(pick(in) == Mode::OFF);
  in.alarm = true;
  CHECK(pick(in) == Mode::ALARM);
  CHECK(std::string(describe(Mode::OK)) == "green: all fine");
  CHECK(std::string(describe(Mode::NO_GRILL)) == "blue: grill not connected");
  CHECK(std::string(describe(Mode::OFF)) == "off");
}

static void alerts() {
  int p = -1;
  std::string tag;
  CHECK(parse_alert("2 21:47 fire\nFire may be out\nPit has dropped to 180°F.", p, tag) && p == 2 && tag == "fire");
  CHECK(parse_alert("1 09:05 done_food1\nFood 1 is done\n...", p, tag) && p == 1 && tag == "done_food1");
  CHECK(parse_alert("1 lid\nLid open\n...", p, tag) && p == 1 && tag == "lid");  // no clock yet
  CHECK(parse_alert("2\nGrill connection lost\n...", p, tag) && p == 2 && tag.empty());
  CHECK(!parse_alert("", p, tag) && p == 0 && tag.empty());
  CHECK(!parse_alert("hello\nworld", p, tag));
  // Which are alarms.
  CHECK(alarm_alert(2, "fire") && alarm_alert(2, "runaway") && alarm_alert(2, "link") && alarm_alert(2, ""));
  CHECK(alarm_alert(1, "done_food1") && alarm_alert(1, "pull_food2") && alarm_alert(1, "probe_food3"));
  CHECK(!alarm_alert(1, "lid") && !alarm_alert(1, "fire_dying") && !alarm_alert(1, "program") && !alarm_alert(1, "fuel"));
  CHECK(!alarm_alert(1, "rest_food1") && !alarm_alert(1, "done") && !alarm_alert(0, "done_food1"));
  // How long it stays red.
  CHECK(alarm_active(false, true, 0) && alarm_active(false, true, ALARM_MS - 1));
  CHECK(!alarm_active(false, true, ALARM_MS) && !alarm_active(false, false, 0));
  CHECK(alarm_active(true, false, 0) && alarm_active(true, true, ALARM_MS * 3));  // the grill's own alarm: while it lasts
  CHECK(alarm_active(false, true, uint32_t(0) - uint32_t(5)) == false);           // (millis() wrapped: an old one)
}

static void night() {
  // 22:00 to 07:00, across midnight.
  CHECK(in_window(22 * 60, 22 * 60, 7 * 60) && in_window(23 * 60 + 59, 22 * 60, 7 * 60) && in_window(0, 22 * 60, 7 * 60));
  CHECK(in_window(6 * 60 + 59, 22 * 60, 7 * 60) && !in_window(7 * 60, 22 * 60, 7 * 60) && !in_window(12 * 60, 22 * 60, 7 * 60));
  CHECK(!in_window(21 * 60 + 59, 22 * 60, 7 * 60));
  // 01:00 to 05:00, the same day.
  CHECK(in_window(60, 60, 300) && in_window(299, 60, 300) && !in_window(300, 60, 300) && !in_window(59, 60, 300));
  // The same hour twice: no window.
  CHECK(!in_window(0, 0, 0) && !in_window(22 * 60, 22 * 60, 22 * 60));
}

static void colours() {
  // Dim by default: 15 % of full.
  const Rgb blue = colour(Mode::NO_GRILL, 0, 15);
  CHECK(blue.r == 0 && blue.g == 0 && blue.b == 38);
  CHECK(colour(Mode::NO_GRILL, 123456, 15) == blue);  // steady
  const Rgb amber = colour(Mode::NO_WIFI, 0, 100);
  CHECK(amber.r == 255 && amber.g == 110 && amber.b == 0);
  CHECK(colour(Mode::OFF, 0, 100) == Rgb{});
  // Brightness kept to 1-100 %.
  CHECK(colour(Mode::NO_GRILL, 0, 500).b == 255 && colour(Mode::NO_GRILL, 0, -3).b == 3);
  // Red flashes twice a second, at double the brightness.
  const Rgb on = colour(Mode::ALARM, 0, 15), off = colour(Mode::ALARM, 250, 15);
  CHECK(on.r == 77 && on.g == 0 && on.b == 0);
  CHECK(off == Rgb{} && colour(Mode::ALARM, 500, 15) == on && colour(Mode::ALARM, 999, 15) == Rgb{} && colour(Mode::ALARM, 749, 15) == on);
  CHECK(colour(Mode::ALARM, 0, 80).r == 255);
  // Green breathes once every 6 s, from 30 % up to the full setting, and never goes dark.
  const Rgb lo = colour(Mode::OK, 0, 100), hi = colour(Mode::OK, 3000, 100), mid = colour(Mode::OK, 1500, 100);
  CHECK(lo.g == 77 && hi.g == 255 && mid.g > lo.g && mid.g < hi.g && lo.r == 0 && lo.b == 0);
  CHECK(colour(Mode::OK, 6000, 100) == lo);
  CHECK(colour(Mode::OK, 0, 5).g >= 1);  // the dimmest setting still shows
  // Purple pulses every 1.5 s, from a fifth of the setting.
  const Rgb p0 = colour(Mode::BUSY, 0, 100), p1 = colour(Mode::BUSY, 750, 100);
  CHECK(p1.r == 150 && p1.b == 255 && p1.g == 0 && p0.b == 51 && p0.r == 30);
  // Which pin.
  CHECK(pin_from_option("GPIO48 (most boards)") == 48 && pin_from_option("GPIO38 (board v1.1)") == 38);
  CHECK(pin_from_option("") == 48 && pin_from_option("something else") == 48);
}

// Section names as regression/run.py reads them (stage core): a name line, then any "  FAIL" lines under it.
static void section(const char *name, void (*fn)()) {
  std::printf("status light: %s\n", name);
  fn();
}

int main() {
  section("which state wins", priorities);
  section("alarm alerts", alerts);
  section("night window", night);
  section("colours and movement", colours);
  std::printf("  %d status light checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
