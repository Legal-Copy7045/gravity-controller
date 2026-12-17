// Smoker display (firmware/display/smoker-display.yaml): the parts that aren't drawing. The pit history the display
// keeps itself, its graph and numbers, and turning Home Assistant's states into the short text on the screen.
// Plain C++ (no ESPHome headers), so tests/test_display.cpp runs it on the host.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace smoker_display {

// ------------------------------------------------------------------ text

// "249°", or "--" when there's no reading.
inline std::string temp(float v) {
  if (std::isnan(v)) return "--";
  char b[16];
  std::snprintf(b, sizeof(b), "%d\xC2\xB0", int(std::lround(v)));
  return b;
}

// Minutes as "6 h 12 min", "45 min" or "" (no value).
inline std::string duration(float minutes) {
  if (std::isnan(minutes) || minutes < 0) return "";
  int m = int(std::lround(minutes));
  char b[24];
  if (m < 60)
    std::snprintf(b, sizeof(b), "%d min", m);
  else if (m % 60 == 0)
    std::snprintf(b, sizeof(b), "%d h", m / 60);
  else
    std::snprintf(b, sizeof(b), "%d h %d min", m / 60, m % 60);
  return b;
}

// A clock time: "2:47 PM", or "14:47" on a 24-hour display.
inline std::string clock(int hour, int minute, bool h24) {
  char b[16];
  if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return "";
  if (h24)
    std::snprintf(b, sizeof(b), "%02d:%02d", hour, minute);
  else
    std::snprintf(b, sizeof(b), "%d:%02d %s", (hour + 11) % 12 + 1, minute, hour < 12 ? "AM" : "PM");
  return b;
}

// Reads "HH:MM" at s[pos]; false if it isn't there.
inline bool read_hhmm(const std::string &s, size_t pos, int &h, int &m) {
  if (pos + 5 > s.size() || s[pos + 2] != ':') return false;
  for (size_t i : {pos, pos + 1, pos + 3, pos + 4})
    if (s[i] < '0' || s[i] > '9') return false;
  h = (s[pos] - '0') * 10 + (s[pos + 1] - '0');
  m = (s[pos + 3] - '0') * 10 + (s[pos + 4] - '0');
  return h < 24 && m < 60;
}

// The controller's "Food N finish time" is "18:40 (18:05-19:25)", "in 2 h 5 min" or "--".
// finish() gives "~6:40 PM" (or the "in ..." text as it is); finish_range() "6:05 - 7:25 PM", or "".
inline std::string finish(const std::string &ft, bool h24) {
  int h, m;
  if (read_hhmm(ft, 0, h, m)) return "~" + clock(h, m, h24);
  if (ft.rfind("in ", 0) == 0) return ft;
  return "";
}
inline std::string finish_range(const std::string &ft, bool h24) {
  int h1, m1, h2, m2;
  size_t open = ft.find('(');
  if (open == std::string::npos || !read_hhmm(ft, open + 1, h1, m1) || !read_hhmm(ft, open + 7, h2, m2)) return "";
  return clock(h1, m1, h24) + " - " + clock(h2, m2, h24);
}

// The name in a cook program ("name: Brisket; pit 250 until ..."), or "" when it has none.
inline std::string program_name(const std::string &program) {
  size_t p = program.find("name:");
  if (p == std::string::npos) return "";
  p += 5;
  while (p < program.size() && program[p] == ' ') p++;
  size_t end = program.find(';', p);
  std::string n = program.substr(p, end == std::string::npos ? std::string::npos : end - p);
  while (!n.empty() && n.back() == ' ') n.pop_back();
  if (n.size() > 2 && n.front() == '"' && n.back() == '"') n = n.substr(1, n.size() - 2);
  return n;
}

// The controller's "Last alert": "P HH:MM\nTitle\nMessage", P the priority (1 = worth a look, 2 = urgent) and HH:MM
// when it was sent (missing when the controller has no clock yet).
struct Alert {
  bool valid{false};
  int priority{1};
  std::string when, title, message;
};
inline Alert parse_alert(const std::string &s) {
  Alert a;
  size_t n1 = s.find('\n');
  if (n1 == std::string::npos) return a;
  size_t n2 = s.find('\n', n1 + 1);
  std::string head = s.substr(0, n1);
  if (!head.empty() && head[0] >= '0' && head[0] <= '9') a.priority = head[0] - '0';
  size_t sp = head.find(' ');
  a.when = sp == std::string::npos ? "" : head.substr(sp + 1);
  a.title = s.substr(n1 + 1, n2 == std::string::npos ? std::string::npos : n2 - n1 - 1);
  a.message = n2 == std::string::npos ? "" : s.substr(n2 + 1);
  a.valid = !a.title.empty();
  return a;
}

// Home Assistant's "unknown", "unavailable" and the controller's "--" mean nothing to show.
inline bool blank(const std::string &s) { return s.empty() || s == "unknown" || s == "unavailable" || s == "--"; }

// One food's second line on the main screen: "In the stall", "Climbing 9°/h", "Pulled - resting".
inline std::string food_line(const std::string &phase, float rate, bool pulled) {
  if (pulled) return "Pulled - resting";
  std::string p = blank(phase) ? "" : phase.substr(0, phase.find(" ("));
  if (p == "Stall" || p == "In the stall") return "In the stall";
  if (!std::isnan(rate) && rate >= 1.0f) {
    char b[24];
    std::snprintf(b, sizeof(b), "Climbing %d\xC2\xB0/h", int(std::lround(rate)));
    return b;
  }
  return p;
}

// ------------------------------------------------------------------ pit history

// The pit temperature and its target, one sample every `step` seconds, for the last 24 hours, kept on the display
// itself (it starts afresh when the display restarts). Times are seconds on the display's own clock.
class PitHistory {
 public:
  struct Sample {
    uint32_t t;
    float pit, target;
  };
  struct Stats {
    bool valid{false};
    float avg{NAN}, low{NAN}, high{NAN}, within{NAN};  // within: % of samples within the band of the target
  };
  struct Scale {
    float lo, hi;
  };

  explicit PitHistory(uint32_t step = 30, uint32_t keep = 24 * 3600) : step_(step), keep_(keep) {}

  // Adds a sample if `step` seconds have passed since the last one (and drops what's older than `keep`).
  bool add(uint32_t t, float pit, float target) {
    if (std::isnan(pit)) return false;
    if (!s_.empty() && t < s_.back().t) s_.clear();  // the clock went backwards: start again rather than stall
    if (!s_.empty() && t < s_.back().t + step_) return false;
    s_.push_back({t, pit, target});
    size_t old = 0;
    while (old < s_.size() && s_[old].t + keep_ < t) old++;
    if (old > 64 || (old > 0 && s_.size() > keep_ / step_ + 64)) s_.erase(s_.begin(), s_.begin() + old);
    return true;
  }
  void clear() { s_.clear(); }
  size_t size() const { return s_.size(); }
  const std::vector<Sample> &samples() const { return s_; }

  // Average, low, high and the share within `band` of the target, over [from, now]. With since_target_change, only
  // the samples since the target last changed (the program's current step) count.
  Stats stats(uint32_t from, uint32_t now, float band, bool since_target_change = false) const {
    Stats st;
    size_t first = this->first_(from), last = s_.size();
    if (since_target_change) {
      for (size_t i = last; i > first + 1; i--) {
        const auto &a = s_[i - 2], &b = s_[i - 1];
        if (!std::isnan(a.target) && !std::isnan(b.target) && std::fabs(a.target - b.target) >= 1.0f) {
          first = i - 1;
          break;
        }
      }
    }
    double sum = 0;
    int n = 0, with_target = 0, in_band = 0;
    for (size_t i = first; i < last && s_[i].t <= now; i++) {
      const auto &x = s_[i];
      sum += x.pit;
      n++;
      st.low = n == 1 ? x.pit : std::min(st.low, x.pit);
      st.high = n == 1 ? x.pit : std::max(st.high, x.pit);
      if (!std::isnan(x.target)) {
        with_target++;
        if (std::fabs(x.pit - x.target) <= band) in_band++;
      }
    }
    if (n == 0) return st;
    st.valid = true;
    st.avg = float(sum / n);
    if (with_target > 0) st.within = 100.0f * in_band / with_target;
    return st;
  }

  // The graph's range: the pit and the target over [from, now], widened to whole multiples of `grid` with at least
  // three gridlines' room.
  Scale scale(uint32_t from, uint32_t now, float grid) const {
    float lo = NAN, hi = NAN;
    for (size_t i = this->first_(from); i < s_.size() && s_[i].t <= now; i++) {
      for (float v : {s_[i].pit, s_[i].target}) {
        if (std::isnan(v)) continue;
        lo = std::isnan(lo) ? v : std::min(lo, v);
        hi = std::isnan(hi) ? v : std::max(hi, v);
      }
    }
    if (std::isnan(lo)) return {0, grid * 3};
    float l = std::floor(lo / grid) * grid, h = std::ceil(hi / grid) * grid;
    while (h - l < grid * 3) {
      h += grid;
      if (h - l < grid * 3) l -= grid;
    }
    if (int(std::lround((h - l) / grid)) % 2) h += grid;  // an even number of steps: the middle line is on the grid
    return {l, h};
  }

  // Points for a graph `w` x `h` pixels (y down) of [from, now]: the pit (target=false) or the target (true, a step
  // line). At most `max_points`: samples are averaged into columns when there are more. Returns how many it wrote.
  int plot(uint32_t from, uint32_t now, int w, int h, Scale sc, bool target, int16_t *xs, int16_t *ys,
           int max_points) const {
    if (now <= from || w < 2 || h < 2 || max_points < 2 || sc.hi <= sc.lo) return 0;
    auto X = [&](uint32_t t) { return int16_t(std::lround(double(t - from) * (w - 1) / double(now - from))); };
    auto Y = [&](float v) {
      float f = (sc.hi - v) / (sc.hi - sc.lo);
      f = std::min(1.0f, std::max(0.0f, f));
      return int16_t(std::lround(f * (h - 1)));
    };
    size_t first = this->first_(from);
    int n = 0;
    if (target) {
      float prev = NAN;
      for (size_t i = first; i < s_.size() && s_[i].t <= now; i++) {
        float v = s_[i].target;
        if (std::isnan(v)) continue;
        if (std::isnan(prev) || std::fabs(v - prev) >= 1.0f) {
          if (!std::isnan(prev) && n + 2 <= max_points) {  // the step: across at the old value, then up/down
            xs[n] = X(s_[i].t), ys[n] = Y(prev), n++;
          }
          if (n + 1 > max_points) break;
          xs[n] = X(s_[i].t), ys[n] = Y(v), n++;
          prev = v;
        }
      }
      if (!std::isnan(prev) && n < max_points) xs[n] = X(now), ys[n] = Y(prev), n++;
      return n;
    }
    size_t count = 0;
    for (size_t i = first; i < s_.size() && s_[i].t <= now; i++) count++;
    if (count == 0) return 0;
    size_t per = (count + max_points - 1) / max_points;  // samples per point
    for (size_t i = first; i < first + count; i += per) {
      size_t end = std::min(first + count, i + per);
      double sum = 0;
      uint64_t tsum = 0;
      for (size_t j = i; j < end; j++) sum += s_[j].pit, tsum += s_[j].t;
      size_t k = end - i;
      xs[n] = X(uint32_t(tsum / k)), ys[n] = Y(float(sum / k)), n++;
    }
    return n;
  }

 protected:
  size_t first_(uint32_t from) const {
    auto it = std::lower_bound(s_.begin(), s_.end(), from, [](const Sample &s, uint32_t t) { return s.t < t; });
    return size_t(it - s_.begin());
  }
  uint32_t step_, keep_;
  std::vector<Sample> s_;
};

// The display's one history (ESPHome declares its globals before these headers are included, so it lives here).
// Seconds since start from millis(), carried past millis()' wrap at 49.7 days (good for 136 years). Call it at least
// once every 49 days (the display calls it every few seconds).
class Uptime {
 public:
  uint32_t seconds(uint32_t ms) {
    if (ms < last_) wraps_++;
    last_ = ms;
    return uint32_t(((uint64_t(wraps_) << 32) | ms) / 1000);
  }

 private:
  uint32_t last_{0}, wraps_{0};
};
inline uint32_t uptime_s(uint32_t ms) {
  static Uptime u;
  return u.seconds(ms);
}

inline PitHistory &history() {
  static PitHistory h;
  return h;
}

// ------------------------------------------------------------------ which foods the main screen shows

// The first three food slots (of up to six) that are in use: a reading, or a name.
inline std::vector<int> foods_in_use(const std::vector<float> &reading, const std::vector<std::string> &name,
                                     size_t show = 3) {
  std::vector<int> out;
  for (size_t i = 0; i < reading.size() && out.size() < show; i++)
    if (!std::isnan(reading[i]) || (i < name.size() && !blank(name[i]))) out.push_back(int(i));
  return out;
}

}  // namespace smoker_display
