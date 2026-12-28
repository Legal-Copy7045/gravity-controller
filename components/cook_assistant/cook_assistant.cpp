#include "cook_assistant.h"
#include "links.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome {
namespace cook_assistant {

static const char *const TAG = "cook_assistant";

static const size_t PROGRAM_MAX = 1024;
struct ProgramBlob {
  char text[PROGRAM_MAX];
};
struct StateBlob {
  uint8_t running;  // 0 none, 1 running, 2 paused, 3 finished on a keep step (still keeping a food warm)
  uint8_t step;
  uint16_t reserved;
  float step_elapsed_min;
  float pit_c;
  uint32_t saved_at_s;  // uptime at save (for sanity only)
};
struct FuelBlob {
  float k[cook::FuelGauge::FUEL_COUNT];
  float w[cook::FuelGauge::FUEL_COUNT];
};
struct HistoryBlob {
  cook::CookRecord r[cook::CookHistory::CAPACITY];
};

// Large blobs are stored as 240-byte chunks (some preference backends, e.g. the host platform used by the
// end-to-end tests, cap an entry at 255 bytes) plus a header chunk with magic, length and CRC, so a layout
// change or a torn write is detected instead of loading garbage.
static const size_t CHUNK = 240;
struct Chunk {
  uint8_t d[CHUNK];
};
struct BlobHeader {
  uint32_t magic;
  uint32_t len;
  uint32_t crc;
};
static uint32_t crc32_bytes(const uint8_t *p, size_t n) {
  uint32_t c = 0xFFFFFFFF;
  for (size_t i = 0; i < n; i++) {
    c ^= p[i];
    for (int k = 0; k < 8; k++)
      c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
  }
  return ~c;
}
class BlobStore {
 public:
  void init(uint32_t base, size_t len) {
    len_ = len;
    header_ = global_preferences->make_preference<BlobHeader>(base, true);
    for (size_t off = 0, i = 1; off < len; off += CHUNK, i++)
      chunks_.push_back(global_preferences->make_preference<Chunk>(base + uint32_t(i), true));
  }
  bool save(const void *data) {
    const uint8_t *p = static_cast<const uint8_t *>(data);
    bool ok = true;
    for (size_t i = 0; i < chunks_.size(); i++) {
      Chunk c{};
      size_t off = i * CHUNK;
      std::memcpy(c.d, p + off, std::min(CHUNK, len_ - off));
      ok = chunks_[i].save(&c) && ok;
    }
    BlobHeader h{0x5C0CB10B, uint32_t(len_), crc32_bytes(p, len_)};
    return header_.save(&h) && ok;
  }
  bool load(void *data) { return this->load_len(data, len_); }
  /// Load a blob saved with a different (older, shorter) length into `data` (at least `len` bytes).
  bool load_len(void *data, size_t len) {
    BlobHeader h{};
    if (len > len_ || !header_.load(&h) || h.magic != 0x5C0CB10B || h.len != len)
      return false;
    uint8_t *p = static_cast<uint8_t *>(data);
    for (size_t i = 0, off = 0; off < len; i++, off += CHUNK) {
      Chunk c{};
      if (!chunks_[i].load(&c))
        return false;
      std::memcpy(p + off, c.d, std::min(CHUNK, len - off));
    }
    return crc32_bytes(p, len) == h.crc;
  }

 protected:
  size_t len_{0};
  ESPPreferenceObject header_;
  std::vector<ESPPreferenceObject> chunks_;
};
static BlobStore history_store, program_store;  // NOLINT

static const uint32_t HISTORY_KEY = 0x5C0C0300;  // + chunk index
static const uint32_t PROGRAM_KEY = 0x5C0C0400;

// JSON helpers: escaped strings, NaN as null.
static std::string json_str(const std::string &v) {
  std::string o = "\"";
  for (char c : v) {
    switch (c) {
      case '"':
        o += "\\\"";
        break;
      case '\\':
        o += "\\\\";
        break;
      case '\n':
        o += "\\n";
        break;
      default:
        if ((unsigned char) c < 0x20)
          o += ' ';
        else
          o += c;
    }
  }
  return o + "\"";
}

static void json_num(std::string &s, const char *key, float v, const char *fmt = "%.2f") {
  char b[48];
  if (std::isnan(v) || std::isinf(v)) {
    std::snprintf(b, sizeof(b), "\"%s\":null", key);
  } else {
    char f[16];
    std::snprintf(f, sizeof(f), "\"%%s\":%s", fmt);
    std::snprintf(b, sizeof(b), f, key, v);
  }
  s += b;
}

// ------------------------------------------------------------ entity helpers

void CANumber::setup() {
  this->pref_ = this->make_entity_preference<float>();
  float v;
  if (!this->pref_.load(&v) || std::isnan(v))
    v = this->initial_;
  if (!std::isnan(v)) {
    this->publish_state(v);
    if (this->on_change_)
      this->on_change_(v);
  }
}
void CANumber::control(float value) {
  this->publish_state(value);
  this->pref_.save(&value);
  if (this->on_change_)
    this->on_change_(value);
}

void CASelect::setup() {
  this->pref_ = this->make_entity_preference<uint32_t>();
  uint32_t idx = this->initial_;
  if (!this->restore_ || !this->pref_.load(&idx) || idx >= this->size())
    idx = this->initial_ < this->size() ? this->initial_ : 0;
  this->publish_state(size_t(idx));
  if (this->on_change_ && this->restore_)
    this->on_change_(idx);
}
void CASelect::control(size_t index) {
  this->publish_state(index);
  uint32_t v = index;
  this->pref_.save(&v);
  if (this->on_change_)
    this->on_change_(index);
}

void CASwitch::setup() {
  auto initial = this->get_initial_state_with_restore_mode();
  bool on = initial.has_value() ? *initial : false;
  this->publish_state(on);
  if (this->on_change_)
    this->on_change_(on);
}
void CASwitch::write_state(bool state) {
  this->publish_state(state);
  if (this->on_change_)
    this->on_change_(state);
}

void CAText::control(const std::string &value) {
  if (this->on_change_)
    this->on_change_(value);
}

// A name of up to 32 characters, kept in flash (a fixed buffer: preferences hold plain structs).
namespace {
struct NameBuf {
  char s[33];
};
}  // namespace
void CAName::setup() {
  this->pref_ = this->make_entity_preference<NameBuf>();
  NameBuf b{};
  if (this->pref_.load(&b)) {
    b.s[sizeof(b.s) - 1] = 0;
    this->publish_state(std::string(b.s));
  } else {
    this->publish_state("");
  }
}
void CAName::control(const std::string &value) {
  std::string v;
  for (char c : value)
    if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7f) v += c;  // no control characters
  while (!v.empty() && v.back() == ' ') v.pop_back();
  size_t start = v.find_first_not_of(' ');
  v = start == std::string::npos ? "" : v.substr(start);
  const size_t max = std::min<size_t>(this->traits.get_max_length() > 0 ? this->traits.get_max_length() : 32, 32);
  if (v.size() > max) {
    v.resize(max);
    while (!v.empty() && (static_cast<unsigned char>(v.back()) & 0xC0) == 0x80) v.pop_back();  // no half a UTF-8
    if (!v.empty() && (static_cast<unsigned char>(v.back()) & 0x80)) v.pop_back();             // character at the end
  }
  this->publish_state(v);
  NameBuf b{};
  std::memcpy(b.s, v.data(), v.size());
  this->pref_.save(&b);
}

std::string FoodProbe::food() const {
  return this->food_name != nullptr && this->food_name->has_state() ? this->food_name->state : std::string();
}
std::string FoodProbe::label() const {
  const std::string f = this->food();
  if (f.empty()) return this->name;
  const std::string sp = this->spot != nullptr && this->spot->has_state() ? this->spot->state : std::string();
  return sp.empty() ? f : f + " (" + sp + ")";
}

// ------------------------------------------------------------ formatting

std::string CookAssistant::fmt_temp_(float c) const {
  char b[16];
  std::snprintf(b, sizeof(b), "%.0f°%s", this->from_c_(c), this->fahrenheit_ ? "F" : "C");
  return b;
}

std::string CookAssistant::fmt_minutes_(float m) const {
  if (std::isnan(m))
    return "--";
  char b[24];
  int mm = int(std::lround(m));
  if (mm >= 60)
    std::snprintf(b, sizeof(b), "%dh %02dm", mm / 60, mm % 60);
  else
    std::snprintf(b, sizeof(b), "%d min", mm);
  return b;
}

double CookAssistant::now_min_() const { return double(millis_64()) / 60000.0; }  // 64-bit: no 49-day wrap

int CookAssistant::minute_of_day_() {
#ifdef USE_TIME
  if (this->time_ != nullptr) {
    auto t = this->time_->now();
    if (t.is_valid())
      return t.hour * 60 + t.minute;
  }
#endif
  return -1;
}

std::vector<std::string> CookAssistant::probe_keys() const {
  std::vector<std::string> k = {"pit"};
  for (auto *p : this->probes_)
    k.push_back(p->key);
  return k;
}

// ------------------------------------------------------------ setup

void CookAssistant::setup() {
  // History
  {
    auto *blob = new HistoryBlob();  // NOLINT: 1.9 kB, keep off the stack
    history_store.init(HISTORY_KEY, sizeof(HistoryBlob));
    program_store.init(PROGRAM_KEY, sizeof(ProgramBlob));
    if (history_store.load(blob)) {
      this->history_.load(blob->r, cook::CookHistory::CAPACITY);
    } else {
      // 0.1.x saved 48-byte records (the same fields without the rest results): convert them.
      static const size_t OLD_REC = 48;
      auto *old = new uint8_t[OLD_REC * cook::CookHistory::CAPACITY];  // NOLINT
      if (history_store.load_len(old, OLD_REC * cook::CookHistory::CAPACITY)) {
        for (size_t i = 0; i < cook::CookHistory::CAPACITY; i++) {
          blob->r[i] = cook::CookRecord{};
          std::memcpy(&blob->r[i], old + i * OLD_REC, OLD_REC);
        }
        this->history_.load(blob->r, cook::CookHistory::CAPACITY);
        ESP_LOGI(TAG, "Cook history converted from 0.1.x (%u cooks)", (unsigned) this->history_.count());
        this->save_history_();
      }
      delete[] old;
    }
    delete blob;
  }
  // Program
  this->state_pref_ = global_preferences->make_preference<StateBlob>(fnv1_hash("cook_program_state_v1"));
  {
    auto *blob = new ProgramBlob();  // NOLINT
    if (program_store.load(blob)) {
      blob->text[PROGRAM_MAX - 1] = 0;
      if (blob->text[0] != 0)
        this->load_program(blob->text, false);  // don't overwrite the saved run state before restoring it
    }
    delete blob;
  }
  this->recovery_setup_();  // before the program: a cook being recovered resumes it instead of leaving it paused
  this->restore_program_state_();

  for (size_t i = 0; i < this->probes_.size(); i++) {
    auto *p = this->probes_[i];
    if (p->profile != nullptr)
      p->profile->set_on_change([this, p](size_t idx) {
        p->predictor.set_profile(int(idx));
        this->refresh_priors_(p, true);
      });
    if (p->weight != nullptr)
      p->weight->set_on_change([this, p](float w) {
        float kg = this->fahrenheit_ ? w * 0.4536f : w;
        p->predictor.set_weight(kg > 0 ? kg : NAN);
        this->refresh_priors_(p, true);
      });
    if (p->wrapped != nullptr)
      p->wrapped->set_on_change([this, i](bool w) { this->set_wrapped(i, w); });
    // The entities restored their values before these callbacks existed: apply them now.
    if (p->profile != nullptr && p->profile->has_state()) {
      auto idx = p->profile->active_index();
      if (idx.has_value())
        p->predictor.set_profile(int(*idx));
    }
    if (p->weight != nullptr && p->weight->has_state() && p->weight->state > 0)
      p->predictor.set_weight(this->fahrenheit_ ? p->weight->state * 0.4536f : p->weight->state);
    if (p->wrapped != nullptr && p->wrapped->state)
      p->predictor.set_wrapped(true);
    this->refresh_priors_(p, true);
  }
  for (size_t i = 0; i < this->probes_.size(); i++) {
    auto *p = this->probes_[i];
    if (p->source != nullptr) {
      p->source->set_on_change([this, p](size_t idx) { this->select_source_(p, idx); });
      auto idx = p->source->active_index();
      if (idx.has_value())
        this->select_source_(p, *idx);
    }
    if (p->target_number != nullptr)
      p->target_number->set_on_change([this, p](float v) { this->sync_target_(p, v); });
    if (p->pulled != nullptr) {
      p->pulled->set_on_change([this, i](bool on) { this->set_pulled(i, on); });
      if (p->pulled->state)
        p->pulled->publish_state(false);  // a reboot ends a rest: start fresh
    }
  }
  {
    FuelBlob fb{};
    this->fuel_pref_ = global_preferences->make_preference<FuelBlob>(0x5C0C0500, true);
    if (this->fuel_pref_.load(&fb))
      for (int f = 0; f < cook::FuelGauge::FUEL_COUNT; f++)
        this->fuel_.set_k(cook::FuelGauge::Fuel(f), fb.k[f], fb.w[f]);
  }
  if (this->fuel_type_ != nullptr) {
    this->fuel_type_->set_on_change([this](size_t idx) { this->fuel_.set_fuel(cook::FuelGauge::Fuel(idx)); });
    auto idx = this->fuel_type_->active_index();
    if (idx.has_value())
      this->fuel_.set_fuel(cook::FuelGauge::Fuel(*idx));
  }
  if (this->program_text_ != nullptr)
    this->program_text_->set_on_change([this](const std::string &t) { this->load_program(t); });
  if (this->preset_select_ != nullptr)
    this->preset_select_->set_on_change([this](size_t idx) { this->select_preset(idx); });

  if (this->history_count_ != nullptr)
    this->history_count_->publish_state(this->history_.count());
  if (this->grill_factor_ != nullptr)
    this->grill_factor_->publish_state(this->history_.grill_factor());
  if (this->cook_active_bs_ != nullptr)
    this->cook_active_bs_->publish_state(false);
  this->publish_program_();
}

void CookAssistant::dump_config() {
  ESP_LOGCONFIG(TAG, "Cook assistant: %u food probe(s), %u preset(s), %u past cook(s), unit %s",
                (unsigned) this->probes_.size(), (unsigned) this->presets_.size(), (unsigned) this->history_.count(),
                this->fahrenheit_ ? "°F" : "°C");
}

void CookAssistant::loop() {
  uint32_t now = millis();
  if (now - this->last_second_ >= 1000) {
    this->last_second_ = now;
    this->tick_second_();
  }
  if (this->last_minute_ == 0 || now - this->last_minute_ >= 60000) {
    this->last_minute_ = now ? now : 1;  // not "now | 1": 1 ms ahead, now - it wraps
    this->tick_minute_();
  }
}

// ------------------------------------------------------------ data

float CookAssistant::pit_c_() const {
  if (this->pit_temp_ == nullptr || !this->pit_temp_->has_state())
    return NAN;
  float v = this->pit_temp_->state;
  return std::isnan(v) ? NAN : this->to_c_(v);
}

float CookAssistant::pit_reported_c_() const {
  if (this->pit_setpoint_ == nullptr)
    return this->runner_.commanded_pit();  // no such sensor: the program's target is all there is
  if (this->pit_setpoint_->has_state() && !std::isnan(this->pit_setpoint_->state))
    return this->to_c_(this->pit_setpoint_->state);
  return NAN;
}

float CookAssistant::pit_setpoint_c_() const {
  const float rep = this->pit_reported_c_();
  return std::isnan(rep) ? this->runner_.commanded_pit() : rep;
}

cook::Environment CookAssistant::environment_() const {
  cook::Environment e;
  auto val = [](sensor::Sensor *s) { return s != nullptr && s->has_state() ? s->state : NAN; };
  float a = val(this->ambient_);
  e.ambient_c = std::isnan(a) ? NAN : (this->ambient_fahrenheit_ ? (a - 32.0f) * 5.0f / 9.0f : a);
  e.humidity = val(this->humidity_);
  float w = val(this->wind_);
  e.wind_kmh = std::isnan(w) ? NAN : w * this->wind_to_kmh_;
  return e;
}

float CookAssistant::probe_target_c_(FoodProbe *p) const {
  if (p->target_number != nullptr && p->target_number->has_state() && !std::isnan(p->target_number->state))
    return this->to_c_(p->target_number->state);
  if (p->active < p->sources.size()) {
    const auto &src = p->sources[p->active];
    if (src.target != nullptr && src.target->has_state() && !std::isnan(src.target->state))
      return src.fahrenheit ? (src.target->state - 32.0f) * 5.0f / 9.0f : src.target->state;
  }
  return NAN;
}

void CookAssistant::refresh_priors_(FoodProbe *p, bool force) {
  float pit = this->runner_.commanded_pit();
  if (std::isnan(pit))
    pit = this->pit_setpoint_c_();
  if (std::isnan(pit))
    pit = this->pit_c_();
  if (!force && !std::isnan(p->last_priors_pit) && !std::isnan(pit) && std::fabs(pit - p->last_priors_pit) < 3.0f)
    return;
  p->last_priors_pit = pit;
  float kg = NAN;
  if (p->weight != nullptr && p->weight->has_state() && p->weight->state > 0)
    kg = this->fahrenheit_ ? p->weight->state * 0.4536f : p->weight->state;
  auto env = this->environment_();
  p->predictor.set_environment(env);
  auto pri = this->history_.priors(p->predictor.profile(), kg, pit, p->predictor.wrapped(), env);
  p->predictor.set_priors(pri);
  if (p->estimate_info != nullptr) {
    // "Experimental" until there is enough history to trust: the dashboard and alerts key off this word.
    char b[220];
    int n = 0;
    if (pri.similar < ETA_TRUSTED_COOKS)
      n += std::snprintf(b + n, sizeof(b) - n, "Experimental (learning: %d of %d similar cooks). ", pri.similar,
                         ETA_TRUSTED_COOKS);
    n += std::snprintf(b + n, sizeof(b) - n, "%s, %d similar past cook%s, grill factor %.2f%s",
                       cook::profiles()[p->predictor.profile()].name, pri.similar, pri.similar == 1 ? "" : "s",
                       this->history_.grill_factor(), std::isnan(env.ambient_c) ? "" : ", weather-adjusted (experimental)");
    if (pri.rests < PULL_TRUSTED_RESTS && n > 0 && n < int(sizeof(b)))
      std::snprintf(b + n, sizeof(b) - n, "; pull-at experimental (%d of %d rests measured)", pri.rests,
                    PULL_TRUSTED_RESTS);
    p->estimate_info->publish_state(b);
  }
}

void CookAssistant::tick_second_() {
  const double now = this->now_min_();
  const float pit = this->pit_c_();
  cook::RunnerInputs in;
  in.temp_c.push_back(pit);
  in.done.push_back(false);
  in.stall_started.push_back(false);
  in.stall_ended.push_back(false);
  in.minute_of_day = this->minute_of_day_();

  for (auto *p : this->probes_) {
    float t = NAN;
    if (p->active < p->sources.size()) {
      const auto &src = p->sources[p->active];
      if (src.temperature != nullptr && src.temperature->has_state() && !std::isnan(src.temperature->state))
        t = src.fahrenheit ? (src.temperature->state - 32.0f) * 5.0f / 9.0f : src.temperature->state;
      this->sync_tick_(p, src);
    }
    if (p->reading != nullptr) {
      float shown = std::isnan(t) ? NAN : std::round(this->from_c_(t) * 10.0f) / 10.0f;
      bool changed = std::isnan(shown) != std::isnan(p->reading->state) ||
                     (!std::isnan(shown) && std::fabs(shown - p->reading->state) >= 0.1f);
      if (!p->reading->has_state() || changed || millis() - p->reading_ms > 60000) {
        p->reading->publish_state(shown);
        p->reading_ms = millis();
      }
    }
    p->predictor.set_target(this->probe_target_c_(p));
    p->predictor.add_sample(now / 60.0, t, pit, this->pit_setpoint_c_());
    p->stall_started_tick = p->predictor.take_stall_started();
    p->stall_ended_tick = p->predictor.take_stall_ended();
    bool done_ev = p->predictor.take_done();
    in.temp_c.push_back(t);
    in.done.push_back(p->predictor.phase() == cook::Phase::DONE || p->predictor.phase() == cook::Phase::RESTING);
    in.stall_started.push_back(p->stall_started_tick);
    in.stall_ended.push_back(p->stall_ended_tick);

    if (p->stall_started_tick) {
      this->notify(p->label() + " stall", p->label() + " has stalled at " + this->fmt_temp_(t) + ". Wrapping will push through it faster.",
                   0, "stall_" + p->key);
    }
    if (p->stall_ended_tick && p->predictor.phase() != cook::Phase::DONE) {
      this->notify(p->label() + " stall over", p->label() + " is climbing again (" + this->fmt_temp_(t) + ").", 0,
                   "stall_" + p->key);
    }
    if (done_ev && !p->done_notified) {
      p->done_notified = true;
      this->notify(p->label() + " is done", p->label() + " reached " + this->fmt_temp_(t) + ".", 1, "done_" + p->key);
    }
    float target = this->probe_target_c_(p);
    if (!std::isnan(target) && (std::isnan(p->last_target_c) || std::fabs(target - p->last_target_c) > 0.3f)) {
      p->approach_notified = false;  // a new target gets its own alerts
      p->done_notified = false;
      p->last_target_c = target;
    }
    if (!std::isnan(t) && !std::isnan(target)) {
      if (!p->approach_notified && t >= target - 3.0f && t < target) {
        p->approach_notified = true;
        this->notify(p->label() + " almost done", p->label() + " is " + this->fmt_temp_(t) + ", target " + this->fmt_temp_(target) + ".",
                     0, "done_" + p->key);
      } else if (t < target - 6.0f) {
        p->approach_notified = false;
        p->done_notified = false;
      }
    }
    bool suspect = p->predictor.probe_suspect();
    if (suspect && !p->suspect_notified) {
      p->suspect_notified = true;
      this->notify(p->label() + " probe check", p->label() + " jumped to " + this->fmt_temp_(t) +
                       ", close to the pit temperature. Is the probe still in the meat?",
                   1, "probe_" + p->key);
    } else if (!suspect) {
      p->suspect_notified = false;
    }
    if (p->probe_warning != nullptr)
      p->probe_warning->publish_state(suspect);
    if (p->stall != nullptr)
      p->stall->publish_state(p->predictor.phase() == cook::Phase::STALL);

    // Rest coach.
    float pull = p->predictor.pull_at();
    // (Not once it's done: "is done" covers that, and a reboot mustn't repeat "time to pull".)
    if (!std::isnan(t) && !std::isnan(pull) && !p->predictor.pulled() && t >= pull && !p->pull_notified &&
        p->predictor.phase() != cook::Phase::WAITING && p->predictor.phase() != cook::Phase::DONE) {
      p->pull_notified = true;
      bool exp = p->predictor.priors().rests < PULL_TRUSTED_RESTS;
      this->notify(p->label() + ": time to pull", p->label() + " is " + this->fmt_temp_(t) + ". Pull it now and it should coast to about " +
                       this->fmt_temp_(target) + " while it rests." +
                       (exp ? " (Experimental: the pull point is a default until a couple of rests have been measured; "
                              "check with your thermometer.)" : ""),
                   1, "pull_" + p->key);
    } else if (!std::isnan(t) && !std::isnan(pull) && t < pull - 5.0f) {
      p->pull_notified = false;
    }
    if (p->pulled != nullptr && p->pulled->state != p->predictor.pulled())
      p->pulled->publish_state(p->predictor.pulled());  // e.g. the probe was unplugged mid-rest
    if (p->predictor.pulled()) {
      float slice = this->slice_c_();
      float left = p->predictor.rest_minutes_to(slice, 21.0f);
      if (!p->rest_notified && !std::isnan(left) && left <= 0.5f && !std::isnan(t) && t <= slice + 0.5f) {
        p->rest_notified = true;
        this->notify(p->label() + " rested", p->label() + " is down to " + this->fmt_temp_(t) + ": ready to slice.", 1,
                     "rest_" + p->key);
      }
      float carry, coolk;
      if (p->predictor.take_rest_result(carry, coolk) && p->predictor.rest_has_record() && p->last_record_seq != 0) {
        if (this->history_.set_rest(p->last_record_seq, carry, coolk))
          this->save_history_();
        ESP_LOGI(TAG, "%s: carryover %.1f°C, rest cooling %.2f/h saved", p->name.c_str(), carry, coolk);
      }
    } else {
      p->rest_notified = false;
    }

    cook::CookRecord rec;
    if (p->predictor.take_completed(rec)) {
      p->last_record_seq = this->history_.add(rec);
      this->save_history_();
      ESP_LOGI(TAG, "%s: cook recorded (k=%.3f, stall %.1fh, total %.1fh)", p->name.c_str(), rec.k_pre, rec.stall_h,
               rec.total_h);
      std::string js = "{";
      js += "\"probe\":" + json_str(p->key) + ",\"name\":" + json_str(p->name) + ",\"profile\":" +
            json_str(cook::profiles()[rec.profile].name) + ",";
      json_num(js, "weight_kg", rec.weight_kg);
      js += std::string(",\"wrapped\":") + ((rec.flags & 1) ? "true" : "false") + ",";
      json_num(js, "pit_c", rec.pit_c, "%.1f");
      js += ",";
      json_num(js, "start_c", rec.start_c, "%.1f");
      js += ",";
      json_num(js, "target_c", rec.target_c, "%.1f");
      js += ",";
      json_num(js, "k_pre", rec.k_pre, "%.4f");
      js += ",";
      json_num(js, "k_post", rec.k_post, "%.4f");
      js += ",";
      json_num(js, "stall_h", rec.stall_h);
      js += ",";
      json_num(js, "total_h", rec.total_h);
      js += ",";
      json_num(js, "ambient_c", rec.ambient_c, "%.1f");
      // How the pit held (this cook so far) and the lid openings, for the journal.
      if (this->st_n_ >= 5)
        js += ",\"pit_held_pct\":" + std::to_string(int(std::lround(100.0f * this->st_in_ / this->st_n_)));
      js += ",\"lid_opens\":" + std::to_string(this->lid_count_);
      json_num(js.append(","), "lid_cost_min", this->lid_count_ ? this->lid_cost_total_ : NAN, "%.0f");
      js += ",\"history_count\":" + std::to_string(this->history_.count()) + "}";
      if (!this->passive())  // the unit in charge files it; the journal entry then reaches the other (peer)
        for (auto *tr : this->complete_triggers_)
          tr->trigger(js);
      if (this->history_count_ != nullptr)
        this->history_count_->publish_state(this->history_.count());
      if (this->grill_factor_ != nullptr)
        this->grill_factor_->publish_state(this->history_.grill_factor());
    }
  }

  // Program
  if (this->runner_.state() == cook::ProgramRunner::State::RUNNING) {
    // Manual override: the reported pit target moved to a new value that isn't ours. A write the grill
    // ignored (idle, link down) leaves the old value in place: retry it instead of pausing.
    float cmd = this->runner_.commanded_pit();
    float rep = this->pit_setpoint_ != nullptr && this->pit_setpoint_->has_state()
                    ? this->to_c_(this->pit_setpoint_->state)
                    : NAN;
    bool settled = millis() - this->last_set_pit_ms_ > 20000;
    if (!std::isnan(cmd) && !std::isnan(rep) && std::fabs(cmd - rep) > 2.0f && settled) {
      // A grill that just came back from a power cut reports its own default target: that's not a manual change.
      const bool recovering = this->rec_ != Rec::NONE || int32_t(this->override_hold_until_ - millis()) > 0;
      bool unchanged = recovering ||
                       (!std::isnan(this->rep_at_write_c_) && std::fabs(rep - this->rep_at_write_c_) <= 1.0f);
      if (unchanged || this->pit_write_failed_) {
        // Not taken: retry every minute; tell the user once after a few tries.
        if (millis() - this->last_set_pit_ms_ > 60000) {
          this->write_retries_++;
          if (this->write_retries_ == 3)
            this->notify("Grill isn't taking the target",
                         "The program set the pit to " + this->fmt_temp_(cmd) +
                             " but the grill still reports " + this->fmt_temp_(rep) +
                             ". The stock controller only accepts targets while it is cooking: start a cook on its panel.",
                         1, "program");
          this->set_pit_(cmd);
        }
        this->override_since_ = -1;
      } else {
        if (this->override_since_ < 0)
          this->override_since_ = now;
        if (now - this->override_since_ > 0.5) {
          this->turbo_off_();
          this->runner_.pause(now, "pit target changed outside the program");
          this->notify("Program paused", "The pit target was changed to " + this->fmt_temp_(rep) +
                                             ". Resume the program to go back to " + this->fmt_temp_(cmd) + ".",
                       0, "program");
          this->override_since_ = -1;
          this->save_program_state_();
        }
      }
    } else {
      this->override_since_ = -1;
      if (!std::isnan(cmd) && !std::isnan(rep) && std::fabs(cmd - rep) <= 2.0f) {
        // Accepted: forget the pre-write value, so a later manual change to it counts as an override.
        this->write_retries_ = 0;
        this->rep_at_write_c_ = NAN;
        this->pit_write_failed_ = false;
      }
    }
    auto out = this->runner_.tick(now, in);
    this->apply_outputs_(out);
  }
  if (!this->rec_boot_pending_)  // after a restart: not before power-cut recovery has decided whether the cook goes on
    this->keep_tick_(in);
  if (this->program_status_ != nullptr) {
    std::string d = this->runner_.describe(now, in, this->probe_keys(), this->fahrenheit_);
    if (!this->program_status_->has_state() || this->program_status_->state != d)
      this->program_status_->publish_state(d);
  }
  if (this->program_state_ != nullptr) {
    std::string s = this->runner_.state_name();
    if (!this->program_state_->has_state() || this->program_state_->state != s)
      this->program_state_->publish_state(s);
  }
  this->update_cook_session_();
  this->check_alerts_();
  this->recovery_tick_();
  // Every 5 minutes while a program runs or is paused (so a restart resumes close to where it was); an idle
  // controller writes nothing (this used to rewrite the flash every 5 minutes forever).
  const auto rs = this->runner_.state();
  // Not while a restored program waits for power-cut recovery: it's held paused, and saving that would make a second
  // power cut look like a program paused by hand.
  if ((rs == cook::ProgramRunner::State::RUNNING || rs == cook::ProgramRunner::State::PAUSED) && !this->prog_restored_ &&
      millis() - this->last_state_save_ > 300000) {
    this->last_state_save_ = millis();
    this->save_program_state_(false);
  }
}

// The cook's plan curve (see FoodProbe::plan): taken once per cook, at its first sound prediction, and kept through
// the end of the cook (so the graph can compare); a new cook in that slot (the probe out, then in again) takes a new one.
void CookAssistant::take_plan_(FoodProbe *p, const std::vector<cook::PlanSegment> &plan, float sp,
                               const cook::Prediction &pr) {
  if (p->plan == nullptr)
    return;
  const auto ph = p->predictor.phase();
  if (ph == cook::Phase::NO_PROBE || ph == cook::Phase::WAITING) {
    p->plan_taken = false;
    return;
  }
  if (p->plan_taken || !pr.valid || pr.minutes <= 0 ||
      !(ph == cook::Phase::WARMING || ph == cook::Phase::STALL || ph == cook::Phase::FINISHING))
    return;
#ifdef USE_TIME
  if (this->time_ == nullptr)
    return;
  auto t = this->time_->now();
  if (!t.is_valid())
    return;
  // At most ~45 points (the text fits a text sensor's 255 characters): a step of 10 minutes or more.
  int step = std::max(10, int(std::ceil(pr.minutes / 45.0f / 5.0f)) * 5);
  auto curve = p->predictor.forecast_curve(plan, sp, step);
  if (curve.size() < 2)
    return;
  std::string out = "1;" + std::to_string(uint32_t(t.timestamp)) + ";" + std::to_string(step) + ";" +
                    (this->fahrenheit_ ? "F" : "C") + ";";
  for (size_t i = 0; i < curve.size() && out.size() < 248; i++)
    out += (i ? "," : "") + std::to_string(int(std::lround(this->from_c_(curve[i]))));
  p->plan_taken = true;
  p->plan->publish_state(out);
  ESP_LOGI(TAG, "%s: plan taken (%u points every %d min)", p->name.c_str(), unsigned(curve.size()), step);
#endif
}

void CookAssistant::tick_minute_() {
  const double now = this->now_min_();
  float sp = this->pit_setpoint_c_();
  bool env_known = this->ambient_ != nullptr || this->humidity_ != nullptr || this->wind_ != nullptr;
  for (auto *p : this->probes_) {
    this->refresh_priors_(p, env_known && p->predictor.phase() <= cook::Phase::WARMING);
    float target = this->probe_target_c_(p);
    // Program probe ids: 0 = pit, 1.. = food probes in config order.
    std::vector<cook::PlanSegment> plan;
    for (size_t i = 0; i < this->probes_.size(); i++)
      if (this->probes_[i] == p)
        plan = this->runner_.plan_for_probe(int(i) + 1, now, target);
    auto pr = p->predictor.predict(plan, sp);
    this->take_plan_(p, plan, sp, pr);
    auto pub = [](sensor::Sensor *s, float v) {
      if (s != nullptr)
        s->publish_state(v);
    };
    pub(p->remaining, pr.valid ? std::round(pr.minutes) : NAN);
    pub(p->remaining_low, pr.valid ? std::round(pr.minutes_low) : NAN);
    pub(p->remaining_high, pr.valid ? std::round(pr.minutes_high) : NAN);
    pub(p->stall_remaining, std::isnan(pr.stall_remaining_min) ? NAN : std::round(pr.stall_remaining_min));
    float rate = p->predictor.rate_c_per_h();
    pub(p->rate, std::isnan(rate) ? NAN : std::round(this->rate_from_c_(rate) * 10.0f) / 10.0f);
    // Whole-cook estimate (works before the probe goes in).
    float pit_for_est = !std::isnan(sp) ? sp : this->pit_c_();
    float est = p->predictor.estimate_total_minutes(4.0f, pit_for_est, plan);
    pub(p->estimated_total, std::isnan(est) ? NAN : std::round(est));
    if (p->phase != nullptr) {
      std::string ph = cook::phase_name(p->predictor.phase());
      if (!pr.valid && pr.reason[0] && p->predictor.phase() != cook::Phase::NO_PROBE)
        ph += std::string(" (") + pr.reason + ")";
      if (!p->phase->has_state() || p->phase->state != ph)
        p->phase->publish_state(ph);
    }
    if (p->finish_time != nullptr) {
      std::string ft = "--";
#ifdef USE_TIME
      if (pr.valid && this->time_ != nullptr) {
        auto t = this->time_->now();
        if (t.is_valid()) {
          time_t ts = t.timestamp + time_t(pr.minutes * 60.0f);
          auto f = ESPTime::from_epoch_local(ts);
          char b[40];
          auto fl = ESPTime::from_epoch_local(t.timestamp + time_t(pr.minutes_low * 60.0f));
          auto fh = ESPTime::from_epoch_local(t.timestamp + time_t(pr.minutes_high * 60.0f));
          std::snprintf(b, sizeof(b), "%02d:%02d (%02d:%02d-%02d:%02d)", f.hour, f.minute, fl.hour, fl.minute, fh.hour,
                        fh.minute);
          ft = b;
        }
      }
#endif
      if (ft == "--" && pr.valid)
        ft = "in " + this->fmt_minutes_(pr.minutes);
      if (!p->finish_time->has_state() || p->finish_time->state != ft)
        p->finish_time->publish_state(ft);
    }
  }
  for (auto *p : this->probes_) {
    if (p->pull_at != nullptr) {
      float v = p->predictor.pull_at();
      p->pull_at->publish_state(std::isnan(v) ? NAN : std::round(this->from_c_(v)));
    }
    if (p->rest_ready != nullptr) {
      float m = p->predictor.rest_minutes_to(this->slice_c_(), 21.0f);
      p->rest_ready->publish_state(std::isnan(m) ? NAN : std::round(m));
    }
  }
  this->tick_fuel_(true);  // the minute tick
  if (this->cook_elapsed_ != nullptr)
    this->cook_elapsed_->publish_state(this->cook_active_ ? std::round(now - this->cook_start_min_) : NAN);
}

// ------------------------------------------------------------ cook session & alerts

void CookAssistant::update_cook_session_() {
  const double now = this->now_min_();
  float pit = this->pit_c_();
  bool program = this->runner_.state() == cook::ProgramRunner::State::RUNNING;
  if (!this->cook_active_) {
    if ((!std::isnan(pit) && pit >= 65.0f) || program) {
      this->cook_active_ = true;
      this->cook_start_min_ = now;
      this->reset_cook_stats_();
      this->pit_reached_ = false;
      this->pit_band_notified_ = this->fire_notified_ = this->lid_notified_ = this->link_notified_ = false;
      this->cool_since_min_ = -1;
      ESP_LOGI(TAG, "Cook session started");
      if (this->cook_active_bs_ != nullptr)
        this->cook_active_bs_->publish_state(true);
    }
    return;
  }
  // End: pit below 49 °C (120 °F) for 20 min with no program running. No reading while the grill's link is down isn't
  // "cold" (a grill power cut: recovery picks the cook up again), unless it has been down longer than recovery waits.
  bool cold = !std::isnan(pit) ? pit < 49.0f
                               : this->link_up_() || (this->link_down_ms_ != 0 && millis() - this->link_down_ms_ > 3600000UL);
  if (this->rec_ != Rec::NONE)
    cold = false;
  if (!program && cold) {
    if (this->cool_since_min_ < 0)
      this->cool_since_min_ = now;
    if (now - this->cool_since_min_ > this->cook_end_min_) {
      this->cook_active_ = false;
      ESP_LOGI(TAG, "Cook session ended after %.0f min", now - this->cook_start_min_);
      // A program that finished on `keep` ends with the cook: it never comes back days later to move the pit.
      if (this->runner_.keep_probe() >= 0) {
        this->runner_.stop();
        this->save_program_state_();
      }
      if (this->cook_active_bs_ != nullptr)
        this->cook_active_bs_->publish_state(false);
    }
  } else {
    this->cool_since_min_ = -1;
  }
}

void CookAssistant::check_alerts_() {
  if (!this->cook_active_)
    return;
  const double now = this->now_min_();
  float pit = this->pit_c_();
  float sp = this->pit_setpoint_c_();
  bool lid_open = this->lid_ != nullptr && this->lid_->has_state() && this->lid_->state;

  // Pit out of band (after it first reached the setpoint).
  // A new setpoint restarts "has the pit reached its target yet".
  if (!std::isnan(sp) && (std::isnan(this->alert_sp_c_) || std::fabs(sp - this->alert_sp_c_) > 3.0f)) {
    this->alert_sp_c_ = sp;
    this->sp_changed_at_ = now;
    this->pit_reached_ = false;
    this->pit_off_since_ = this->fire_low_since_ = -1;
  }
  // Pit trend over 5 minutes (one sample a minute).
  if (!std::isnan(pit) && now - this->pit_hist_last_min_ >= 1.0) {
    this->pit_hist_last_min_ = now;
    this->pit_hist_.push_back(pit);
    if (this->pit_hist_.size() > 6)
      this->pit_hist_.erase(this->pit_hist_.begin());
  }
  bool falling = this->pit_hist_.size() >= 6 && this->pit_hist_.back() < this->pit_hist_.front() - 1.0f;
  if (!std::isnan(pit) && !std::isnan(sp)) {
    if (std::fabs(pit - sp) < 5.0f)
      this->pit_reached_ = true;
    bool out = this->pit_reached_ && !lid_open && std::fabs(pit - sp) > 14.0f;  // 25 °F
    if (out) {
      if (this->pit_off_since_ < 0)
        this->pit_off_since_ = now;
      if (now - this->pit_off_since_ > this->w_(10) && !this->pit_band_notified_) {
        this->pit_band_notified_ = true;
        this->notify("Pit temperature off", "Pit is " + this->fmt_temp_(pit) + ", target " + this->fmt_temp_(sp) + ".",
                     1, "pit_band");
      }
    } else {
      this->pit_off_since_ = -1;
      if (std::fabs(pit - sp) < 8.0f)
        this->pit_band_notified_ = false;
    }
    // After the lid has been open, the pit needs a while to come back: a dip then isn't a fire problem.
    const bool lid_grace = lid_open || (this->lid_closed_at_ >= 0 && now - this->lid_closed_at_ < this->w_(10));
    const bool rising = this->pit_hist_.size() >= 6 && this->pit_hist_.back() > this->pit_hist_.front() + 1.0f;
    // The fire is struggling (a warning before "Fire may be out"): the grill has been on all of the last 10 minutes
    // (the stock controller's flag; no separate fan bit is known yet), yet the pit is under target and falling. With
    // plenty of charcoal left by the estimate, the likely cause is charcoal hung up in the chute (it bridges and stops
    // feeding the fire); with little left, the hopper is running out.
    {
      int fan_min = 0;  // fan_hist_: one sample a minute, last 10 (kept by the fuel gauge's minute tick)
      for (uint8_t f : this->fan_hist_) fan_min += f;
      const bool struggling = this->pit_reached_ && !lid_grace && this->fan_hist_.size() >= 10 && fan_min >= 8 &&
                              sp - pit > 5.5f && falling;  // 10 °F under and falling
      if (struggling && !this->fire_dying_notified_ && !this->fire_notified_) {
        this->fire_dying_notified_ = true;
        const float hrs = this->fuel_.hours_left();
        const std::string where = "Pit " + this->fmt_temp_(pit) + " and falling (target " + this->fmt_temp_(sp) + ").";
        if (std::isfinite(hrs) && hrs < 1.5f) {
          this->notify("The fire may be dying", where + " The charcoal estimate is low: top up the hopper.", 1,
                       "fire_dying");
        } else if (std::isfinite(hrs)) {
          this->notify("Charcoal may be stuck in the chute",
                       where + " There should be about " + this->fmt_minutes_(hrs * 60.0f) +
                           " of charcoal left, so it has probably hung up in the chute: tap the hopper or the chute "
                           "(carefully, it's hot) to get it moving, and check the ash isn't choking the fire.",
                       1, "hang_up");
        } else {
          this->notify("The fire may be dying",
                       where + " Check the hopper has charcoal, the chute isn't jammed (tap it) and the ash isn't "
                               "choking the fire.",
                       1, "fire_dying");
        }
      } else if (sp - pit < 3.0f) {
        this->fire_dying_notified_ = false;
      }
    }
    // Running away: well over the target and still climbing with the lid closed (a grease fire, or air getting in
    // round the fan's flap, the hopper lid or the ash door) for 5 minutes, or far over it and not coming down. Not
    // while a program has Turbo on (a sear), nor in the 10 minutes after the target changed (a lowered target takes a
    // while to come down to).
    {
      const float over = pit - sp;
      // (Turbo quiets it for its first 30 minutes only: a sear is short.)
      const bool quiet = (this->turbo_commanded_ && now - this->turbo_on_at_ < this->w_(30)) || now - this->sp_changed_at_ < this->w_(10);
      // A lid opening and the 10 minutes after it (fresh air flares the fire) don't count, as for the other fire
      // alerts; above the grill's own maximum it alerts whenever the lid is closed.
      const bool away = !lid_open && this->cook_active_ && !quiet &&
                        ((!lid_grace && ((over > 28.0f && rising) || (over > 56.0f && !falling))) ||
                         pit > this->pit_max_c_ + 8.0f);
      if (away) {
        if (this->runaway_since_ < 0)
          this->runaway_since_ = now;
        if (now - this->runaway_since_ >= this->w_(5) && !this->runaway_notified_) {
          this->runaway_notified_ = true;
          this->notify("Pit temperature running away",
                       "Pit " + this->fmt_temp_(pit) + (rising ? " and still rising" : "") + ", " +
                           this->fmt_temp_delta_(over) + " over the " + this->fmt_temp_(sp) + " target" +
                           ". Possibly a grease fire, or air getting in (the fan's flap, the hopper lid, the ash door). "
                           "Keep the lid closed, close the hopper lid and the ash door, and keep an eye on it.",
                       2, "runaway");
        }
      } else {
        this->runaway_since_ = -1;
        if (over < 14.0f)
          this->runaway_notified_ = false;
      }
    }
    // Fire out: > 28 °C (50 °F) below target and still falling for 15 min.
    bool low = this->pit_reached_ && !lid_grace && sp - pit > 28.0f && falling;
    if (low) {
      if (this->fire_low_since_ < 0)
        this->fire_low_since_ = now;
      if (now - this->fire_low_since_ > this->w_(15) && !this->fire_notified_) {
        this->fire_notified_ = true;
        this->notify("Fire may be out", "Pit has dropped to " + this->fmt_temp_(pit) + " (target " +
                                            this->fmt_temp_(sp) + "). Check the charcoal hopper.",
                     2, "fire");
      }
    } else if (sp - pit < 14.0f) {
      this->fire_low_since_ = -1;
      this->fire_notified_ = false;
    }
  }
  if (!std::isnan(pit))
    this->last_pit_c_ = pit;

  this->track_lid_(lid_open, now, pit, sp);
  this->track_stability_(lid_open, now, pit, sp);

  // Lid open for more than 2 minutes.
  if (lid_open) {
    if (this->lid_open_since_ < 0)
      this->lid_open_since_ = now;
    if (now - this->lid_open_since_ > 2 && !this->lid_notified_) {
      this->lid_notified_ = true;
      this->notify("Lid open", "The grill lid has been open for more than 2 minutes.", 1, "lid");
    }
  } else {
    this->lid_open_since_ = -1;
    this->lid_notified_ = false;
  }

  // Link to the grill lost during a cook.
  bool link_down = this->link_ != nullptr && this->link_->has_state() && !this->link_->state;
  if (link_down) {
    if (this->link_lost_since_ < 0)
      this->link_lost_since_ = now;
    if (now - this->link_lost_since_ > 2 && !this->link_notified_) {
      this->link_notified_ = true;
      this->notify("Grill connection lost", "No data from the grill for 2 minutes during a cook.", 2, "link");
    }
  } else {
    if (this->link_notified_)
      this->notify("Grill connection restored", "Receiving data from the grill again.", 0, "link");
    this->link_lost_since_ = -1;
    this->link_notified_ = false;
  }
}

void CookAssistant::notify(const std::string &title, const std::string &message, int priority, const std::string &tag) {
  ESP_LOGI(TAG, "Notify [%d] %s: %s", priority, title.c_str(), message.c_str());
  // The unit in charge sends cook alerts; news about this unit itself (its own firmware update) only it can send.
  if (this->passive() && tag != "update")
    return;
  if (this->alerts_switch_ != nullptr && !this->alerts_switch_->state && priority < 2)
    return;  // alerts muted (critical ones still go out)
  for (auto *t : this->notify_triggers_)
    t->trigger(title, message, priority, tag);
}

// ------------------------------------------------------------ programs

void CookAssistant::set_pit_(float c) {
  if (std::isnan(c))
    return;
  if (std::isnan(this->last_commanded_c_) || std::fabs(c - this->last_commanded_c_) > 0.5f)
    this->write_retries_ = 0;  // a new target gets its own retry count and notice
  this->last_set_pit_ms_ = millis();
  this->pit_write_failed_ = false;
  this->rep_at_write_c_ = this->pit_setpoint_ != nullptr && this->pit_setpoint_->has_state()
                              ? this->to_c_(this->pit_setpoint_->state)
                              : NAN;
  this->last_commanded_c_ = c;
  // Round inside the grill's range (in °C a rounded value could land just outside it).
  float lo = std::ceil(this->from_c_(this->pit_min_c_) - 0.05f), hi = std::floor(this->from_c_(this->pit_max_c_) + 0.05f);
  float v = std::max(lo, std::min(hi, std::round(this->from_c_(c))));
  if (this->passive())
    return;  // the unit in charge sets it
  for (auto *t : this->set_pit_triggers_)
    t->trigger(v);
  for (auto *p : this->probes_)
    this->refresh_priors_(p, true);
}

void CookAssistant::apply_outputs_(const cook::RunnerOutputs &o) {
  if (o.set_pit)
    this->set_pit_(o.pit_c);
  if (o.turbo >= 0) {
    this->turbo_commanded_ = o.turbo == 1;
    if (o.turbo == 1)
      this->turbo_on_at_ = this->now_min_();
    if (!this->passive())
      for (auto *t : this->turbo_triggers_)
        t->trigger(o.turbo == 1);
  }
  for (const auto &m : o.notifications)
    this->notify(this->runner_.program().name.empty() ? "Cook program" : this->runner_.program().name, m, 1, "program");
  if (o.step_changed && !o.finished) {
    char b[48];
    std::snprintf(b, sizeof(b), "Step %u of %u", unsigned(this->runner_.step() + 1),
                  unsigned(this->runner_.program().steps.size()));
    std::string msg = b;
    float cp = this->runner_.commanded_pit();
    if (!std::isnan(cp))
      msg += ": pit to " + this->fmt_temp_(cp);
    this->notify("Program step", msg, 0, "program");
  }
  if (o.finished)
    this->notify("Program finished", std::isnan(this->runner_.commanded_pit())
                                         ? std::string("The cook program has finished.")
                                         : "The cook program has finished; holding " +
                                               this->fmt_temp_(this->runner_.commanded_pit()) + ".",
                 1, "program");
  if (o.shutdown)
    this->notify("Shutdown", "Cook program requested shutdown. Let the fire burn out with the lid closed.", 1,
                 "program");
  if (o.finished || o.shutdown)
    this->turbo_off_();  // a program never leaves the fan flat out once it's done
  if (o.step_changed || o.finished)
    this->save_program_state_();
}

std::string CookAssistant::parsed_program() const {
  if (!this->runner_.loaded()) return "";
  return cook::format_program(this->runner_.program(), this->probe_keys(), this->fahrenheit_);
}

bool CookAssistant::fit_program(const std::string &text, std::string &fixed, std::string &note, std::string &why) {
  cook::Program prog;
  if (!cook::parse_program(text, this->probe_keys(), this->fahrenheit_, prog, why))
    return false;
  note.clear();
  // An AI's program never goes above "AI max pit" (below the grill's own highest): an answer asking for a hotter fire
  // is brought down, and the note says so.
  const float hi = this->ai_max_c_();
  const bool capped = hi < this->pit_max_c_ - 0.3f;
  for (size_t i = 0; i < prog.steps.size(); i++) {
    float pc = prog.steps[i].pit_c;
    if (std::isnan(pc) || (pc >= this->pit_min_c_ - 0.3f && pc <= hi + 0.3f))
      continue;
    float to = std::max(this->pit_min_c_, std::min(hi, pc));
    note += std::string(note.empty() ? "" : "; ") + "step " + std::to_string(i + 1) + ": " + this->fmt_temp_(pc) +
            " changed to " + this->fmt_temp_(to) +
            (pc < to ? " (the lowest the grill holds)" : capped ? " (the AI max pit)" : " (the grill's highest)");
    prog.steps[i].pit_c = to;
  }
  // No links anywhere: a step's notification text goes straight to the owner's phone.
  auto has_link = [](const std::string &t) { return links::has_link(t); };  // (also bare domains: example.co/x)
  if (has_link(prog.name)) {
    why = "it contains a link";
    return false;
  }
  for (const auto &st : prog.steps)
    if (has_link(st.notify) || has_link(st.notify_done)) {
      why = "it contains a link";
      return false;
    }
  // An AI's keep step is clamped to a food temperature low enough that the pit it needs (up to the food + 40 °C) stays
  // under the AI max pit; Turbo is left out altogether (the fan flat out would undo the AI max pit).
  const float keep_hi = std::max(40.0f, std::min(95.0f, hi - 40.0f));
  bool turbo_noted = false;
  std::vector<cook::Step> kept;
  // After a Turbo-only sear (given the AI max pit below), the steps that set no pit of their own go back to the pit the
  // program itself set last: Turbo never changed the grill's target, so that's where the original program stood.
  bool after_sear = false;
  float sear_restore = NAN;
  auto own_pit_before = [&](size_t i) {
    float prev = NAN;
    for (size_t j = i; j-- > 0 && std::isnan(prev);)
      prev = prog.steps[j].pit_c;
    return std::isnan(prev) ? std::max(this->pit_min_c_, std::min(hi, 107.2f)) : prev;  // (else 225 °F)
  };
  for (size_t i = 0; i < prog.steps.size(); i++) {
    cook::Step st = prog.steps[i];
    if (st.keep_probe >= 0 && !(st.keep_c >= 40.0f && st.keep_c <= keep_hi + 0.01f)) {
      const float to = std::max(40.0f, std::min(keep_hi, std::isnan(st.keep_c) ? 60.0f : st.keep_c));
      note += std::string(note.empty() ? "" : "; ") + "step " + std::to_string(i + 1) + ": keep " +
              this->fmt_temp_(st.keep_c) + " changed to " + this->fmt_temp_(to) +
              (to < 95.0f - 0.01f && st.keep_c > to ? " (so the pit it needs stays under the AI max pit)" : "");
      st.keep_c = to;
    }
    if (st.turbo == 1 && !turbo_noted) {
      turbo_noted = true;
      note += std::string(note.empty() ? "" : "; ") + "step " + std::to_string(i + 1) +
              ": Turbo left out (an AI's program can't use it: it would take the pit past the AI max pit)";
    }
    const bool was_turbo = st.turbo >= 0;
    st.turbo = -1;
    const bool action = !std::isnan(st.pit_c) || st.hold || st.keep_probe >= 0 || !st.notify.empty() || st.shutdown;
    bool pit_wait = false;
    for (const auto &c : st.until)
      pit_wait = pit_wait || (c.type == cook::Condition::PROBE_GTE && c.probe == 0);
    if (prog.steps[i].turbo == 1 && action && std::isnan(st.pit_c) && !st.hold && st.keep_probe < 0 && !st.shutdown &&
        pit_wait) {
      // `turbo on until pit >= 600 notify "Searing"`: a sear with a notification, the same as one without (below).
      st.pit_c = hi;
      note += std::string(note.empty() ? "" : "; ") + "step " + std::to_string(i + 1) + ": the pit set to " +
              this->fmt_temp_(hi) + " instead";
      after_sear = true;
      sear_restore = own_pit_before(i);
      kept.push_back(st);
      continue;
    }
    if (was_turbo && !action) {
      if (st.until.empty())
        continue;  // a bare `turbo on|off`: nothing left of it
      if (prog.steps[i].turbo == 1) {
        // `turbo on until pit >= 600` (a sear): as hot as an AI plan may go instead, and a pit it can reach.
        st.pit_c = hi;
        for (auto &c : st.until)
          if (c.type == cook::Condition::PROBE_GTE && c.probe == 0 && c.value > hi - 5.0f)
            c.value = hi - 5.0f;
        note += std::string(note.empty() ? "" : "; ") + "step " + std::to_string(i + 1) + ": the pit set to " +
                this->fmt_temp_(hi) + " instead";
        after_sear = true;
        sear_restore = own_pit_before(i);
        kept.push_back(st);
        continue;
      } else {
        // `turbo off until food1 >= 195`: a wait at the pit the program itself set last (the AI's own steps, so not
        // the AI max pit a Turbo-only sear just before was given).
        st.pit_c = own_pit_before(i);
      }
    }
    if (after_sear && std::isnan(st.pit_c) && !st.hold && st.keep_probe < 0 && !st.shutdown)
      st.pit_c = sear_restore;  // (`turbo off notify "..."`, or any step after the sear without a pit of its own)
    if (!std::isnan(st.pit_c) || st.hold || st.keep_probe >= 0 || st.shutdown)
      after_sear = false;
    kept.push_back(st);
  }
  if (after_sear) {
    // The sear was the last step left (a bare `turbo off` after it, dropped): end back at the program's own pit.
    cook::Step back;
    back.pit_c = sear_restore;
    kept.push_back(back);
  }
  // A step that waits for the pit to reach a temperature it can't reach would never end: the AI max pit (or the step's
  // own pit) less 5 °C (9 °F) is as high as such a wait may ask (`pit 600 until pit >= 590` capped to 450 °F waits for 441).
  float in_force = NAN;  // the pit the program has set by this step
  for (size_t i = 0; i < kept.size(); i++) {
    auto &st = kept[i];
    if (!std::isnan(st.pit_c))
      in_force = st.pit_c;
    else if (st.hold || st.keep_probe >= 0)
      in_force = NAN;  // (the controller moves the pit itself)
    const float reach = std::min(hi, std::isnan(in_force) ? hi : in_force) - 5.0f;
    for (auto &c : st.until)
      if (c.type == cook::Condition::PROBE_GTE && c.probe == 0 && c.value > reach + 0.01f) {
        note += std::string(note.empty() ? "" : "; ") + "step " + std::to_string(i + 1) + ": waits for the pit to reach " +
                this->fmt_temp_(reach) + " instead of " + this->fmt_temp_(c.value) + " (a pit it can reach)";
        c.value = reach;
      }
  }
  prog.steps = kept;
  if (prog.steps.empty()) {
    why = "nothing is left once Turbo is taken out";
    return false;
  }
  fixed = cook::format_program(prog, this->probe_keys(), this->fahrenheit_);
  if (fixed.size() >= PROGRAM_MAX) {
    why = "too long for the controller (" + std::to_string(fixed.size()) + " characters)";
    return false;
  }
  cook::Program check;  // what Load will see: never offer a program the controller would refuse
  std::string err;
  if (!cook::parse_program(fixed, this->probe_keys(), this->fahrenheit_, check, err)) {
    why = "after the changes it can't be read (" + err + ")";
    return false;
  }
  return true;
}

void CookAssistant::report_program_error(const std::string &e) {
  ESP_LOGW(TAG, "Program error: %s", e.c_str());
  if (this->program_error_ != nullptr)
    this->program_error_->publish_state(e);
}

bool CookAssistant::load_program(const std::string &text, bool persist) {
  if (text.size() >= PROGRAM_MAX) {  // it couldn't be saved whole (a restart would resume a cut-down program)
    const std::string e = "the program is too long (" + std::to_string(text.size()) + " characters; at most " +
                          std::to_string(PROGRAM_MAX - 1) + ")";
    ESP_LOGW(TAG, "Program error: %s", e.c_str());
    if (this->program_error_ != nullptr) this->program_error_->publish_state(e);
    return false;
  }
  cook::Program prog;
  std::string err;
  if (!cook::parse_program(text, this->probe_keys(), this->fahrenheit_, prog, err)) {
    ESP_LOGW(TAG, "Program error: %s", err.c_str());
    if (this->program_error_ != nullptr)
      this->program_error_->publish_state(err);
    return false;
  }
  auto fail = [this](const std::string &e) {
    ESP_LOGW(TAG, "Program error: %s", e.c_str());
    if (this->program_error_ != nullptr)
      this->program_error_->publish_state(e);
    return false;
  };
  for (size_t i = 0; i < prog.steps.size(); i++) {
    const auto &st = prog.steps[i];
    // Keep: a food holding temperature (40-95 °C, 104-203 °F), not a pit one.
    if (st.keep_probe >= 0 && !(st.keep_c >= 40.0f && st.keep_c <= 95.0f))
      return fail("step " + std::to_string(i + 1) + ": keep " + this->fmt_temp_(st.keep_c) + " isn't a food temperature (" +
                  this->fmt_temp_(40.0f) + "-" + this->fmt_temp_(95.0f) + ")");
    // Turbo (the fan flat out) can't be left on where the program stays: a hold or keep step, or the last one.
    bool turbo = false;
    for (size_t k = 0; k <= i; k++)
      if (prog.steps[k].turbo >= 0)
        turbo = prog.steps[k].turbo == 1;
    if (turbo && (st.hold || i + 1 == prog.steps.size()))
      return fail("step " + std::to_string(i + 1) + ": Turbo would stay on; turn it off (turbo off) before the program "
                  "holds or ends");
  }
  for (size_t i = 0; i < prog.steps.size(); i++) {
    float pc = prog.steps[i].pit_c;
    if (std::isnan(pc))
      continue;
    if (pc < this->pit_min_c_ - 0.3f || pc > this->pit_max_c_ + 0.3f) {
      if (!persist) {
        // A program saved before an update: keep it, clamped, rather than lose a running cook.
        prog.steps[i].pit_c = std::max(this->pit_min_c_, std::min(this->pit_max_c_, pc));
        ESP_LOGW(TAG, "Saved program step %u: pit clamped into the grill's range", unsigned(i + 1));
        continue;
      }
      return fail("step " + std::to_string(i + 1) + ": pit " + this->fmt_temp_(pc) + " is outside the grill's range " +
                  this->fmt_temp_(this->pit_min_c_) + "-" + this->fmt_temp_(this->pit_max_c_));
    }
  }
  if (persist && (this->runner_.state() == cook::ProgramRunner::State::RUNNING ||
                  this->runner_.state() == cook::ProgramRunner::State::PAUSED))
    return fail("a program is running: stop it before loading another");
  this->prog_restored_ = this->keep_restored_ = false;  // a new program: recovery never restores the old one onto it
  this->runner_.load(prog);
  this->program_source_ = text;
  if (this->program_error_ != nullptr)
    this->program_error_->publish_state("");
  if (persist) {
    auto *blob = new ProgramBlob();  // NOLINT
    std::strncpy(blob->text, text.c_str(), PROGRAM_MAX - 1);
    program_store.save(blob);
    delete blob;
  }
  ESP_LOGI(TAG, "Loaded program '%s' with %u steps", prog.name.c_str(), (unsigned) prog.steps.size());
  this->publish_program_();
  if (persist) {
    this->save_program_state_();
    this->mirror_out_("load " + text);
  }
  return true;
}

void CookAssistant::publish_program_() {
  if (this->program_text_ != nullptr) {
    std::string t = this->program_source_;
    if (t.size() > 255)
      t = t.substr(0, 252) + "...";
    this->program_text_->publish_state(t);
  }
}

void CookAssistant::select_preset(size_t index) {
  if (index >= this->presets_.size())
    return;  // "Custom" or out of range
  this->load_program(this->presets_[index].second);
}

void CookAssistant::start_program() {
  this->mirror_out_("start");
  this->prog_restored_ = this->keep_restored_ = false;  // the user's choice: power-cut recovery doesn't bring the old state back
  if (!this->runner_.loaded()) {
    this->notify("No program", "Load a program or pick a preset first.", 0, "program");
    return;
  }
  auto o = this->runner_.start(this->now_min_());
  this->apply_outputs_(o);
  this->save_program_state_();
}
void CookAssistant::pause_program() {
  this->mirror_out_("pause");
  // The user's choice now: power-cut recovery doesn't bring the old state back. A restored keep-warm stays marked as
  // restored (Pause, Resume and Skip don't replace it): if the cook isn't resumed, recovery still ends it.
  this->prog_restored_ = false;
  this->turbo_off_any_();        // a paused sear doesn't keep the fan flat out
  this->runner_.pause(this->now_min_(), "paused by user");
  this->save_program_state_();
}
void CookAssistant::resume_program() {
  this->mirror_out_("resume");
  this->prog_restored_ = false;  // (keep_restored_ stays: see pause_program)
  auto o = this->runner_.resume(this->now_min_());
  this->apply_outputs_(o);
  // A sear step paused (by the user, an override or a restart) had its Turbo turned off: on again with the step.
  if (this->runner_.state() == cook::ProgramRunner::State::RUNNING && o.turbo < 0)
    this->restore_turbo_(true);
  this->save_program_state_();
}
void CookAssistant::skip_step() {
  this->mirror_out_("skip");
  this->prog_restored_ = false;  // (keep_restored_ stays: see pause_program)
  const bool was_paused = this->runner_.state() == cook::ProgramRunner::State::PAUSED;
  auto o = this->runner_.skip(this->now_min_());
  this->apply_outputs_(o);
  // As resume: a sear that goes on into the next step gets its Turbo back (the pause turned it off).
  if (was_paused && this->runner_.state() == cook::ProgramRunner::State::RUNNING && o.turbo < 0)
    this->restore_turbo_(true);
}
void CookAssistant::turbo_off_any_() {
  // After a restart turbo_commanded_ is false (RAM only) though the grill may still have the program's Turbo on.
  if (!this->turbo_commanded_ && this->runner_.turbo_in_effect())
    this->turbo_commanded_ = true;
  this->turbo_off_();
}
void CookAssistant::restore_turbo_(bool running) {
  // turbo_commanded_ lives in RAM: after a restart, take it from the program (the last `turbo on|off` up to its step).
  if (!this->runner_.turbo_in_effect())
    return;
  this->turbo_commanded_ = true;
  if (!running) {
    this->turbo_off_();
    return;
  }
  this->turbo_on_at_ = this->now_min_();
  if (!this->passive())
    for (auto *t : this->turbo_triggers_)
      t->trigger(true);
}
void CookAssistant::turbo_off_() {
  if (!this->turbo_commanded_)
    return;
  this->turbo_commanded_ = false;
  if (!this->passive())
    for (auto *t : this->turbo_triggers_)
      t->trigger(false);
}

void CookAssistant::stop_program() {
  this->mirror_out_("stop");
  this->prog_restored_ = this->keep_restored_ = false;
  this->turbo_off_any_();
  this->runner_.stop();
  this->save_program_state_();
}

void CookAssistant::save_program_state_(bool sync) {
  StateBlob s{};
  auto st = this->runner_.state();
  s.running = st == cook::ProgramRunner::State::RUNNING  ? 1
              : st == cook::ProgramRunner::State::PAUSED ? 2
              : this->runner_.keep_probe() >= 0 && this->cook_active_ ? 3  // finished on `keep`, during the cook
                                                         : 0;
  s.step = uint8_t(this->runner_.step());
  s.step_elapsed_min = float(this->runner_.step_elapsed_min(this->now_min_()));
  s.pit_c = this->runner_.commanded_pit();
  s.saved_at_s = 0;  // (was the uptime: every save then differed, so a paused program rewrote the flash every 5 min)
  this->state_pref_.save(&s);
  // Program events are rare: write them through now so a power cut right after doesn't lose them
  // (ESPHome otherwise batches preference writes for up to a minute).
  if (sync)
    global_preferences->sync();
}

void CookAssistant::restore_program_state_() {
  StateBlob s{};
  if (!this->state_pref_.load(&s) || s.running == 0 || !this->runner_.loaded())
    return;
  if (s.running == 3) {
    // Finished on a keep step ("Keep Food 1 warm"), saved during a cook. Only a cook being recovered goes on keeping
    // (power-cut recovery decides, and ends it if it doesn't resume the cook); otherwise it's over: it never comes
    // back to move the pit in a later cook.
    if (!this->rec_boot_pending_) {
      this->runner_.stop();
      this->save_program_state_();
      ESP_LOGI(TAG, "Saved keep-warm program ended (no cook to carry on)");
      return;
    }
    this->runner_.restore(s.step, s.step_elapsed_min, this->now_min_(), false, true);
    this->keep_restored_ = true;
    ESP_LOGW(TAG, "Restored program: keeping a food warm (step %u), if the cook is resumed", s.step + 1);
    return;
  }
  // Resume as paused: a reboot mid-cook should not silently change anything;
  // the user (or HA automation) resumes. The setpoint stays on the grill.
  this->runner_.restore(s.step, s.step_elapsed_min, this->now_min_(), false);
  ESP_LOGW(TAG, "Restored program at step %u (paused after restart)", s.step + 1);
  this->prog_restored_ = true;
  this->prog_restored_step_ = s.step;
  this->prog_restored_elapsed_ = s.step_elapsed_min;
  this->prog_restored_running_ = s.running == 1;
  if (this->rec_boot_pending_)
    return;  // a cook to recover: power-cut recovery resumes it (cook_assistant_recovery.cpp) and says so
  this->prog_restored_ = false;
  this->set_timeout(30000, [this]() {
    this->restore_turbo_(false);  // a step that had Turbo on: the grill may still have it on; paused means off
    this->notify("Controller restarted", "The cook program was restored at step " +
                                             std::to_string(this->runner_.step() + 1) + " and is paused. Resume it to continue.",
                 1, "program");
  });
}

void CookAssistant::pit_write_result(bool ok) {
  if (!ok) {
    this->pit_write_failed_ = true;
    ESP_LOGW(TAG, "Pit target write failed (no writable link to the grill, or out of range)");
  }
}

void CookAssistant::set_wrapped(size_t probe, bool wrapped) {
  if (probe >= this->probes_.size())
    return;
  auto *p = this->probes_[probe];
  p->predictor.set_wrapped(wrapped);
  this->refresh_priors_(p, true);
}

void CookAssistant::save_history_() {
  auto *blob = new HistoryBlob();  // NOLINT
  this->history_.save(blob->r, cook::CookHistory::CAPACITY);
  history_store.save(blob);
  delete blob;
  global_preferences->sync();
}

void CookAssistant::clear_history() {
  this->mirror_out_("clear_history");
  this->history_.clear();
  this->save_history_();
  if (this->history_count_ != nullptr)
    this->history_count_->publish_state(0);
  if (this->grill_factor_ != nullptr)
    this->grill_factor_->publish_state(1.0f);
  for (auto *p : this->probes_)
    this->refresh_priors_(p, true);
}

std::string CookAssistant::state_json() {
  std::string s = "{";
  s += std::string("\"unit\":\"") + (this->fahrenheit_ ? "F" : "C") + "\",";
  json_num(s, "pit", std::isnan(this->pit_c_()) ? NAN : this->from_c_(this->pit_c_()), "%.0f");
  s += ",";
  float sp = this->pit_setpoint_c_();
  json_num(s, "pit_target", std::isnan(sp) ? NAN : this->from_c_(sp), "%.0f");
  s += ",\"cook_minutes\":" + std::to_string(this->cook_active_ ? int(this->now_min_() - this->cook_start_min_) : 0);
  s += ",";
  json_num(s, "fuel_percent", this->fuel_.known() ? this->fuel_.level_fraction() * 100.0f : NAN, "%.0f");
  s += ",";
  json_num(s, "fuel_hours_left", this->fuel_.hours_left(), "%.1f");
  s += ",\"fuel\":" + json_str(this->fuel_.fuel() == cook::FuelGauge::LUMP ? "lump" : "briquettes");
  s += ",\"program\":\"" + std::string(this->runner_.state_name()) + "\",\"probes\":[";
  for (size_t i = 0; i < this->probes_.size(); i++) {
    auto *p = this->probes_[i];
    auto &pr = p->predictor;
    if (i)
      s += ",";
    s += "{\"key\":" + json_str(p->key) + ",\"name\":" + json_str(p->name) + ",\"profile\":" +
         json_str(cook::profiles()[pr.profile()].name) + ",\"phase\":" + json_str(cook::phase_name(pr.phase())) + ",";
    float t = pr.current_temp();
    json_num(s, "temp", std::isnan(t) ? NAN : this->from_c_(t), "%.0f");
    s += ",";
    float tg = this->probe_target_c_(p);
    json_num(s, "target", std::isnan(tg) ? NAN : this->from_c_(tg), "%.0f");
    s += ",";
    json_num(s, "rate_per_h", std::isnan(pr.rate_c_per_h()) ? NAN : this->rate_from_c_(pr.rate_c_per_h()), "%.1f");
    s += ",";
    json_num(s, "weight", p->weight != nullptr && p->weight->has_state() ? p->weight->state : NAN, "%.1f");
    s += std::string(",\"wrapped\":") + (pr.wrapped() ? "true" : "false") + ",";
    json_num(s, "minutes_remaining", p->remaining != nullptr && p->remaining->has_state() ? p->remaining->state : NAN, "%.0f");
    s += ",";
    json_num(s, "minutes_low", p->remaining_low != nullptr && p->remaining_low->has_state() ? p->remaining_low->state : NAN, "%.0f");
    s += ",";
    json_num(s, "minutes_high", p->remaining_high != nullptr && p->remaining_high->has_state() ? p->remaining_high->state : NAN, "%.0f");
    s += ",";
    json_num(s, "stall_elapsed_h", pr.stall_elapsed_h());
    s += ",\"similar_cooks\":" + std::to_string(pr.priors().similar) + "}";
  }
  s += "]}";
  return s;
}

float CookAssistant::slice_c_() const {
  if (this->slice_ != nullptr && this->slice_->has_state() && !std::isnan(this->slice_->state))
    return this->to_c_(this->slice_->state);
  return 65.5f;  // 150 °F
}

// ------------------------------------------------------------ fuel gauge

void CookAssistant::save_fuel_() {
  FuelBlob fb{};
  for (int f = 0; f < cook::FuelGauge::FUEL_COUNT; f++) {
    fb.k[f] = this->fuel_.k(cook::FuelGauge::Fuel(f));
    fb.w[f] = this->fuel_.k_weight(cook::FuelGauge::Fuel(f));
  }
  this->fuel_pref_.save(&fb);
  global_preferences->sync();
}

void CookAssistant::fuel_level(float percent) {
  this->mirror_out_("fuel_level " + std::to_string(percent));
  if (!std::isfinite(percent)) return;  // (NaN would read as a full hopper)
  this->fuel_.level(this->now_min_() / 60.0, percent / 100.0f);
  this->fuel_low_notified_ = this->fuel_short_notified_ = false;
  if (this->fuel_.take_k_updated()) {
    ESP_LOGI(TAG, "Fuel burn rate re-learned (actual/predicted %.2f)", this->fuel_.last_ratio());
    this->save_fuel_();
  }
  this->tick_fuel_(false);
}
void CookAssistant::fuel_refilled(float percent) {
  this->mirror_out_("fuel_refilled " + std::to_string(percent));
  if (!std::isfinite(percent)) return;
  this->fuel_.refill_to(this->now_min_() / 60.0, percent / 100.0f);
  this->fuel_low_notified_ = this->fuel_short_notified_ = false;
  this->tick_fuel_(false);
}
void CookAssistant::fuel_added(float percent) {
  this->mirror_out_("fuel_added " + std::to_string(percent));
  if (!std::isfinite(percent)) return;
  this->fuel_.add(this->now_min_() / 60.0, percent / 100.0f);
  this->fuel_low_notified_ = this->fuel_short_notified_ = false;
  this->tick_fuel_(false);
}
void CookAssistant::fuel_end(float percent) {
  this->mirror_out_("fuel_end " + std::to_string(percent));
  if (!std::isfinite(percent)) return;
  this->fuel_.end(this->now_min_() / 60.0, percent / 100.0f);
  if (this->fuel_.take_k_updated()) {
    ESP_LOGI(TAG, "Fuel burn rate re-learned at the end of the cook (actual/predicted %.2f)", this->fuel_.last_ratio());
    this->save_fuel_();
  }
  this->tick_fuel_(false);
}

void CookAssistant::tick_fuel_(bool minute) {
  // Fan duty over the last 10 minutes (bridge: the stock controller's fan-on bit), one sample per minute tick
  // and only while the grill link is up (a stale state isn't the fan).
  bool link_ok = this->link_ == nullptr || (this->link_->has_state() && this->link_->state);
  if (minute && link_ok && this->fan_ != nullptr && this->fan_->has_state()) {
    this->fan_hist_.push_back(this->fan_->state ? 1 : 0);
    if (this->fan_hist_.size() > 10)
      this->fan_hist_.erase(this->fan_hist_.begin());
  }
  float fan = NAN;
  if (!this->fan_hist_.empty()) {
    int on = 0;
    for (auto v : this->fan_hist_)
      on += v;
    fan = float(on) / this->fan_hist_.size();
  }
  this->fuel_.update(this->now_min_() / 60.0, this->pit_c_(), this->environment_().ambient_c, fan);
  bool known = this->fuel_.known();
  float lvl = this->fuel_.level_fraction(), hrs = this->fuel_.hours_left(), kg = this->fuel_.kg_left();
  ESP_LOGD(TAG, "Fuel: pit %.1f°C, fan %.2f, rate %.3f kg/h, level %.2f, %.1f h left", this->pit_c_(), fan,
           this->fuel_.rate_kg_h(), lvl, hrs);
  if (this->fuel_level_ != nullptr)
    this->fuel_level_->publish_state(known ? std::round(lvl * 100.0f) : NAN);
  if (this->fuel_left_ != nullptr)
    this->fuel_left_->publish_state(known ? std::round((this->fahrenheit_ ? kg * 2.2046f : kg) * 10.0f) / 10.0f : NAN);
  if (this->fuel_hours_ != nullptr)
    this->fuel_hours_->publish_state(known && !std::isnan(hrs) ? std::round(hrs * 10.0f) / 10.0f : NAN);
  if (this->fuel_basis_ != nullptr) {
    float w = this->fuel_.k_weight(this->fuel_.fuel());
    const char *type = this->fuel_.fuel() == cook::FuelGauge::LUMP ? "lump" : "briquettes";
    char b[160];
    if (!this->fuel_learned_())
      std::snprintf(b, sizeof(b), "Experimental: default burn rate for %s (learned from %.1f of %.0f kg). Log the start "
                    "and the finish of a cook to teach it your grill.", type, w, FUEL_TRUSTED_KG);
    else
      std::snprintf(b, sizeof(b), "Learned from about %.0f kg of %s burned on this grill", w, type);
    if (!this->fuel_basis_->has_state() || this->fuel_basis_->state != b)
      this->fuel_basis_->publish_state(b);
  }
  if (this->fuel_rate_ != nullptr) {
    float r = this->fuel_.rate_kg_h();
    this->fuel_rate_->publish_state(std::isnan(r) ? NAN : std::round((this->fahrenheit_ ? r * 2.2046f : r) * 100.0f) / 100.0f);
  }
  std::string empty = "--";
#ifdef USE_TIME
  if (known && !std::isnan(hrs) && this->time_ != nullptr) {
    auto now = this->time_->now();
    if (now.is_valid()) {
      auto e = ESPTime::from_epoch_local(now.timestamp + time_t(hrs * 3600.0f));
      char b[16];
      std::snprintf(b, sizeof(b), "%02d:%02d", e.hour, e.minute);
      empty = b;
    }
  }
#endif
  if (empty == "--" && known && !std::isnan(hrs))
    empty = "in " + this->fmt_minutes_(hrs * 60.0f);
  if (this->fuel_empty_ != nullptr && (!this->fuel_empty_->has_state() || this->fuel_empty_->state != empty))
    this->fuel_empty_->publish_state(empty);
  if (!known || std::isnan(hrs) || !this->cook_active_)
    return;
  // Alerts: running low, or won't last to the predicted finish.
  if (hrs < 1.5f && !this->fuel_low_notified_) {
    this->fuel_low_notified_ = true;
    this->notify("Charcoal running low", std::string(this->fuel_learned_() ? "" : "(Experimental estimate) ") + "About " + this->fmt_minutes_(hrs * 60.0f) + " of charcoal left (" +
                                            std::to_string(int(std::round(lvl * 100))) + "% of the hopper). Top it up.",
                 hrs < 0.75f ? 2 : 1, "fuel");
  }
  float finish = NAN;
  for (auto *p : this->probes_)
    if (p->remaining != nullptr && p->remaining->has_state() && !std::isnan(p->remaining->state))
      finish = std::isnan(finish) ? p->remaining->state : std::max(finish, p->remaining->state);
  if (!std::isnan(finish) && finish > hrs * 60.0f + 20.0f && !this->fuel_short_notified_) {
    this->fuel_short_notified_ = true;
    this->notify("Charcoal won't last", std::string(this->fuel_learned_() ? "" : "(Experimental estimate) ") + "The hopper should run out " + this->fmt_minutes_(finish - hrs * 60.0f) +
                                            " before the food is done. Top it up within " + this->fmt_minutes_(hrs * 60.0f * 0.7f) + ".",
                 1, "fuel_short");
  }
}

// ------------------------------------------------------------ forecast, rest

void CookAssistant::set_forecast(const std::vector<float> &minutes, const std::vector<float> &temps) {
  std::vector<std::pair<float, float>> f;
  for (size_t i = 0; i < minutes.size() && i < temps.size(); i++) {
    if (std::isnan(minutes[i]) || std::isnan(temps[i]))
      continue;
    float c = this->ambient_fahrenheit_ ? (temps[i] - 32.0f) * 5.0f / 9.0f : temps[i];
    f.push_back({minutes[i], c});
  }
  for (auto *p : this->probes_)
    p->predictor.set_ambient_forecast(f, this->now_min_() / 60.0);
  ESP_LOGD(TAG, "Forecast: %u points", (unsigned) f.size());
}

void CookAssistant::select_source_(FoodProbe *p, size_t idx) {
  if (idx >= p->sources.size())
    return;
  if (idx != p->active) {
    ESP_LOGI(TAG, "%s now reads %s", p->name.c_str(), p->sources[idx].name.c_str());
    // A different thermometer: its history isn't this one's. Start the slot afresh (learned history is kept).
    p->predictor.end_cook();  // keeps a finish that is still waiting to be committed
    p->pull_notified = false;
  }
  p->active = idx;
  p->last_source_target = NAN;  // pick up the new source's own target, if it has one
  p->pushed_target = NAN;
}

// Slot target <-> a source's own target (the grill's probe targets). Rules:
//  * the slot's target is the truth; changing it pushes it to the source;
//  * while a push is in flight (8 s), anything else the source reports is a stale echo and is ignored;
//  * a later change on the source itself (the grill's panel) is adopted as the slot's target;
//  * if the source still differs with nothing in flight (e.g. the idle grill ignored the write), push again every 10 s;
//  * only the first slot reading a source syncs with it; other slots on the same source leave its target alone.
static const uint32_t SYNC_PENDING_MS = 8000, SYNC_RETRY_MS = 10000;

bool CookAssistant::sync_owner_(const FoodProbe *p, const ProbeSource &src) const {
  for (auto *q : this->probes_) {
    if (q == p)
      return true;
    if (q->active < q->sources.size() && q->sources[q->active].target == src.target)
      return false;  // an earlier slot reads the same source
  }
  return true;
}

float CookAssistant::slot_in_source_(const FoodProbe *p, const ProbeSource &src) const {
  if (p->target_number == nullptr || !p->target_number->has_state() || std::isnan(p->target_number->state))
    return NAN;
  float c = this->to_c_(p->target_number->state);
  return std::round(src.fahrenheit ? c * 9.0f / 5.0f + 32.0f : c);
}

void CookAssistant::push_target_(FoodProbe *p, const ProbeSource &src, float v) {
  if (this->passive())
    return;  // the unit in charge sends it
  if (src.sync == nullptr || std::isnan(v))
    return;
  p->pushed_target = v;
  p->push_ms = millis();
  auto call = src.sync->make_call();
  call.set_value(v);
  call.perform();
}

void CookAssistant::sync_tick_(FoodProbe *p, const ProbeSource &src) {
  // (A source with a target but nothing to write it to, e.g. a thermometer's own alarm, is read-only: changes made
  // on it are adopted, nothing is ever sent back.)
  if (src.target == nullptr || !this->sync_owner_(p, src))
    return;
  float st = src.target->has_state() ? src.target->state : NAN;
  if (std::isnan(st)) {
    p->last_source_target = NAN;  // link down / no target: the next reading is a "first" one
    p->pushed_target = NAN;
    // Connected, but the source has no target at all: a grill that restarted forgets its probe targets. During a cook,
    // in the 10 minutes after the grill reconnects or is switched on, the slot's target goes back to it. (Outside that
    // window a target cleared at the grill stays cleared.)
    const float want = this->slot_in_source_(p, src);
    const uint32_t now = millis();
    if (src.sync != nullptr && this->link_up_() && this->cook_active_ && int32_t(this->resync_until_ - now) > 0 &&
        !std::isnan(want) && now - p->push_ms >= SYNC_RETRY_MS) {
      this->push_target_(p, src, want);
      p->pushed_target = NAN;  // nothing to compare against yet: the next reading decides
    }
    return;
  }
  st = std::round(st);
  float want = this->slot_in_source_(p, src);
  uint32_t now = millis();
  if (!std::isnan(p->pushed_target)) {
    if (st == p->pushed_target) {
      p->pushed_target = NAN;  // delivered
      p->last_source_target = st;
      return;
    }
    if (now - p->push_ms < SYNC_PENDING_MS)
      return;  // still in flight: what the source reports is the old value
    p->pushed_target = NAN;  // not taken (idle grill, link trouble): the retry below handles it
    p->last_source_target = st;
  }
  if (std::isnan(p->last_source_target)) {
    p->last_source_target = st;  // first reading: the slot wins
  } else if (st != p->last_source_target) {
    p->last_source_target = st;  // changed on the source itself: adopt it
    if (p->target_number != nullptr) {
      float c = src.fahrenheit ? (st - 32.0f) * 5.0f / 9.0f : st;
      float v = std::round(this->from_c_(c) * 2.0f) / 2.0f;
      if (v >= p->target_number->traits.get_min_value() && v <= p->target_number->traits.get_max_value()) {
        auto call = p->target_number->make_call();
        call.set_value(v);
        call.perform();  // saved; sync_target_ sees the source already has it
      }
      return;
    }
  }
  if (src.sync != nullptr && !std::isnan(want) && want != st && now - p->push_ms >= SYNC_RETRY_MS)
    this->push_target_(p, src, want);
}

void CookAssistant::sync_target_(FoodProbe *p, float value) {
  if (p->active >= p->sources.size() || std::isnan(value))
    return;
  auto &src = p->sources[p->active];
  if (src.sync == nullptr || src.target == nullptr || !this->sync_owner_(p, src))
    return;
  float v = this->slot_in_source_(p, src);
  if (std::isnan(v))
    return;
  if (src.target->has_state() && std::round(src.target->state) == v && std::isnan(p->pushed_target))
    return;  // the source already has it
  if (!std::isnan(p->pushed_target) && p->pushed_target == v)
    return;  // already on its way
  this->push_target_(p, src, v);
}

void CookAssistant::set_pulled(size_t probe, bool pulled) {
  if (probe >= this->probes_.size())
    return;
  auto *p = this->probes_[probe];
  p->predictor.set_pulled(this->now_min_() / 60.0, pulled);
  if (pulled)
    p->rest_notified = false;
  // The switch shows what the predictor did (no probe reading: nothing to rest).
  if (p->pulled != nullptr)
    p->pulled->publish_state(p->predictor.pulled());
}

std::string CookAssistant::history_json() {
  std::string s = "[";
  bool first = true;
  for (const auto &r : this->history_.records()) {
    if (!first)
      s += ",";
    first = false;
    s += "{\"profile\":" + json_str(r.profile < cook::profile_count() ? cook::profiles()[r.profile].name : "?") + ",";
    json_num(s, "weight_kg", r.weight_kg);
    s += std::string(",\"wrapped\":") + ((r.flags & 1) ? "true" : "false") + ",";
    json_num(s, "pit_c", r.pit_c, "%.0f");
    s += ",";
    json_num(s, "target_c", r.target_c, "%.0f");
    s += ",";
    json_num(s, "ambient_c", r.ambient_c, "%.0f");
    s += ",";
    json_num(s, "stall_h", r.stall_h);
    s += ",";
    json_num(s, "total_h", r.total_h);
    s += ",";
    json_num(s, "carryover_c", r.carryover_c, "%.1f");
    s += "}";
  }
  return s + "]";
}

}  // namespace cook_assistant
}  // namespace esphome

namespace esphome {
namespace cook_assistant {

// ------------------------------------------------------------ two units on one grill

void CookAssistant::apply_mirrored(const std::string &cmd) {
  this->mirroring_in_ = true;
  const size_t sp = cmd.find(' ');
  const std::string verb = cmd.substr(0, sp), arg = sp == std::string::npos ? "" : cmd.substr(sp + 1);
  const float num = arg.empty() ? NAN : float(std::atof(arg.c_str()));
  if (verb == "start") this->start_program();
  else if (verb == "pause") this->pause_program();
  else if (verb == "resume") this->resume_program();
  else if (verb == "skip") this->skip_step();
  else if (verb == "stop") this->stop_program();
  else if (verb == "clear_history") this->clear_history();
  else if (verb == "load") this->load_program(arg);
  else if (verb == "fuel_level" && std::isfinite(num)) this->fuel_level(num);
  else if (verb == "fuel_refilled" && std::isfinite(num)) this->fuel_refilled(num);
  else if (verb == "fuel_added" && std::isfinite(num)) this->fuel_added(num);
  else if (verb == "fuel_end" && std::isfinite(num)) this->fuel_end(num);
  else ESP_LOGW(TAG, "Unknown command from the paired unit: %s", verb.c_str());
  this->mirroring_in_ = false;
}

std::string CookAssistant::program_snapshot() {
  const auto st = this->runner_.state();
  const int running = st == cook::ProgramRunner::State::RUNNING  ? 1
                      : st == cook::ProgramRunner::State::PAUSED ? 2
                      : st == cook::ProgramRunner::State::IDLE   ? 0
                                                                 : 4;  // finished
  const double now = this->now_min_();
  char b[96];
  std::snprintf(b, sizeof(b), "%d %u %.2f %d %.2f|", running, unsigned(this->runner_.step()),
                this->runner_.step_elapsed_min(now), this->cook_active_ ? 1 : 0,
                this->cook_active_ ? now - this->cook_start_min_ : 0.0);
  return std::string(b) + (this->runner_.loaded() ? this->program_source_ : std::string());
}

void CookAssistant::adopt_program_snapshot(const std::string &snap) {
  const size_t bar = snap.find('|');
  if (bar == std::string::npos)
    return;
  int running = 0, cook = 0;
  unsigned step = 0;
  double step_min = 0, cook_min = 0;
  if (std::sscanf(snap.substr(0, bar).c_str(), "%d %u %lf %d %lf", &running, &step, &step_min, &cook, &cook_min) != 5)
    return;
  const std::string program = snap.substr(bar + 1);
  const double now = this->now_min_();
  this->mirroring_in_ = true;
  // The cook: the same start (it shows how long it's been going).
  if (cook && !this->cook_active_) {
    this->cook_active_ = true;
    this->cook_start_min_ = now - std::max(0.0, cook_min);
    this->reset_cook_stats_();
    this->cool_since_min_ = -1;
    if (this->cook_active_bs_ != nullptr)
      this->cook_active_bs_->publish_state(true);
    ESP_LOGI(TAG, "Cook session taken from the paired unit");
  } else if (cook && std::fabs((now - this->cook_start_min_) - cook_min) > 2.0) {
    this->cook_start_min_ = now - std::max(0.0, cook_min);
  }
  // The program: the same text, at the same place.
  if (!program.empty() && program != this->program_source_) {
    if (this->runner_.state() == cook::ProgramRunner::State::RUNNING ||
        this->runner_.state() == cook::ProgramRunner::State::PAUSED)
      this->runner_.stop();
    this->load_program(program);
  }
  if (this->runner_.loaded()) {
    const auto st = this->runner_.state();
    const int mine = st == cook::ProgramRunner::State::RUNNING  ? 1
                     : st == cook::ProgramRunner::State::PAUSED ? 2
                     : st == cook::ProgramRunner::State::IDLE   ? 0
                                                                : 4;
    const bool off = mine != running || this->runner_.step() != step ||
                     std::fabs(this->runner_.step_elapsed_min(now) - step_min) > 1.0;
    if (off) {
      if (running == 1 || running == 2 || running == 4)
        this->runner_.restore(step, step_min, now, running == 1, running == 4);
      else
        this->runner_.stop();
      this->save_program_state_();
      ESP_LOGI(TAG, "Program position taken from the paired unit (step %u)", step + 1);
    }
  }
  this->mirroring_in_ = false;
}

std::vector<EntityBase *> CookAssistant::not_synced() const {
  // Kept in step by the mirrored "load" (the text entity holds at most 255 characters).
  std::vector<EntityBase *> v;
  if (this->program_text_ != nullptr)
    v.push_back(this->program_text_);
  if (this->preset_select_ != nullptr)
    v.push_back(this->preset_select_);
  return v;
}

}  // namespace cook_assistant
}  // namespace esphome
