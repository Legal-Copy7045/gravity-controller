// The bridge's status light (firmware/status-light.yaml): the ESP32-S3-DevKitC-1's onboard WS2812 LED. What it shows
// and how it moves, worked out here with no ESPHome in sight so `make -C tests` checks it (tests/test_status_light.cpp).
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace status_light {

// Highest priority first.
enum class Mode : uint8_t {
  OFF,       // turned off, or the night window (alarms still show)
  ALARM,     // red, flashing: an alarm (fire out, runaway pit, food done, probe check, the grill's own alarm)
  BUSY,      // purple, pulsing: a pairing request waiting for Allow, or a firmware update installing
  NO_WIFI,   // amber: not on the Wi-Fi
  NO_GRILL,  // blue: on the Wi-Fi, the grill not connected
  OK,        // green, breathing slowly: the grill connected, all fine
};

struct Inputs {
  bool enabled{true};    // the "Status light" switch
  bool night{false};     // inside the "off at night" window (and that switch is on)
  bool alarm{false};     // alarm_active() below
  bool pairing{false};   // a pairing request waits for Allow on this unit
  bool updating{false};  // a firmware update is installing
  bool wifi{false};
  bool grill{false};     // "Grill connected"
};

inline Mode pick(const Inputs &in) {
  if (!in.enabled) return Mode::OFF;
  if (in.alarm) return Mode::ALARM;  // even at night: someone looking at the bridge then wants to know
  if (in.night) return Mode::OFF;
  if (in.pairing || in.updating) return Mode::BUSY;
  if (!in.wifi) return Mode::NO_WIFI;
  if (!in.grill) return Mode::NO_GRILL;
  return Mode::OK;
}

// For the "Status light" diagnostic text sensor and the device page.
inline const char *describe(Mode m) {
  switch (m) {
    case Mode::ALARM: return "red, flashing: alarm";
    case Mode::BUSY: return "purple, pulsing: pairing or update";
    case Mode::NO_WIFI: return "amber: no Wi-Fi";
    case Mode::NO_GRILL: return "blue: grill not connected";
    case Mode::OK: return "green: all fine";
    default: return "off";
  }
}

// How long an alarm alert keeps the light red (the smoker display rings an urgent one for as long).
static constexpr uint32_t ALARM_MS = 600000;

// The controller's newest alert (base.yaml's "Last alert": "P HH:MM tag\ntitle\nmessage", the time and tag
// optional): its priority and tag. False when it isn't one (empty, or cleared).
inline bool parse_alert(const std::string &s, int &priority, std::string &tag) {
  priority = 0;
  tag.clear();
  const std::string line = s.substr(0, s.find('\n'));
  if (line.empty() || line[0] < '0' || line[0] > '9') return false;
  priority = line[0] - '0';
  size_t i = 1;
  while (i < line.size()) {
    while (i < line.size() && line[i] == ' ') i++;
    size_t j = line.find(' ', i);
    if (j == std::string::npos) j = line.size();
    const std::string w = line.substr(i, j - i);
    if (!w.empty() && w.find(':') == std::string::npos) tag = w;  // (the HH:MM is the one with a colon)
    i = j;
  }
  return true;
}

// Which alerts are alarms: every urgent one (fire out, runaway pit, grill connection lost during a cook) and the food
// ones that want someone at the grill now (done, time to pull, a probe reading that jumped).
inline bool alarm_alert(int priority, const std::string &tag) {
  if (priority >= 2) return true;
  if (priority < 1) return false;
  for (const char *p : {"done_", "pull_", "probe_"})
    if (tag.compare(0, std::char_traits<char>::length(p), p) == 0) return true;
  return false;
}

// The light is red while the grill itself alarms, or for ALARM_MS after an alarm alert (until a newer alert that
// isn't one replaces it). age_ms: since that alert arrived.
inline bool alarm_active(bool grill_alarm, bool last_alert_is_alarm, uint32_t age_ms) {
  return grill_alarm || (last_alert_is_alarm && age_ms < ALARM_MS);
}

// The "off at night" window, in minutes after midnight in the controller's time zone: from `from` up to (not
// including) `until`, across midnight when from > until. from == until: no window.
inline bool in_window(int now_min, int from_min, int until_min) {
  if (from_min == until_min) return false;
  if (from_min < until_min) return now_min >= from_min && now_min < until_min;
  return now_min >= from_min || now_min < until_min;
}

struct Rgb {
  uint8_t r{0}, g{0}, b{0};
  bool operator==(const Rgb &o) const { return r == o.r && g == o.g && b == o.b; }
  bool operator!=(const Rgb &o) const { return !(*this == o); }
};

// 0..1, smooth: 0 at t = 0, 1 halfway through the period.
inline float wave(uint32_t ms, uint32_t period_ms) {
  const float ph = float(ms % period_ms) / float(period_ms);
  return 0.5f - 0.5f * std::cos(ph * 6.2831853f);
}

// The colour to show at `ms` (millis()) for a mode, at `brightness` percent (5-100: the "Status light brightness"
// setting; the light is dim by default). An alarm flashes twice a second at double the brightness (up to full), so
// it stands out from across the garage; busy pulses every 1.5 s; all fine breathes once every 6 s.
inline Rgb colour(Mode m, uint32_t ms, int brightness) {
  if (brightness < 1) brightness = 1;
  if (brightness > 100) brightness = 100;
  float level = brightness / 100.0f;
  uint8_t r = 0, g = 0, b = 0;
  switch (m) {
    case Mode::ALARM:
      r = 255;
      level = std::fmin(1.0f, level * 2.0f) * ((ms % 500) < 250 ? 1.0f : 0.0f);
      break;
    case Mode::BUSY:
      r = 150, b = 255;
      level *= 0.2f + 0.8f * wave(ms, 1500);
      break;
    case Mode::NO_WIFI:
      r = 255, g = 110;
      break;
    case Mode::NO_GRILL:
      b = 255;
      break;
    case Mode::OK:
      g = 255;
      level *= 0.3f + 0.7f * wave(ms, 6000);
      break;
    default:
      return {};
  }
  auto ch = [&](uint8_t c) -> uint8_t {
    if (c == 0 || level <= 0.0f) return 0;
    const long v = std::lround(c * level);
    return uint8_t(v < 1 ? 1 : v > 255 ? 255 : v);  // a lit channel stays lit, however dim
  };
  return {ch(r), ch(g), ch(b)};
}

// The "Status light pin" select's options: the LED is on GPIO48 on most DevKitC-1 boards, GPIO38 on v1.1.
inline int pin_from_option(const std::string &option) { return option.find("38") != std::string::npos ? 38 : 48; }

}  // namespace status_light
