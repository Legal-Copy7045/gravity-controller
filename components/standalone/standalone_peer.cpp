// What a paired unit (components/peer, docs/two-units.md) keeps the same as this one: the settings, the PIN, the plan,
// the AI pitmaster, the cook journal with its replays and the grill photo. The two units belong to the same household; the bytes go
// only over the paired link (sealed: ChaCha20 + HMAC, a key made at pairing). They are records, never code: each is
// checked for its size and version before it is used.

#include "standalone.h"

#include <cstdlib>
#include <cstring>

#include "esphome/core/log.h"
#ifdef USE_TIME_TIMEZONE
#include "esphome/components/time/posix_tz.h"
#endif

namespace esphome {
namespace standalone {

static const char *const TAG = "standalone.peer";

template<typename T> static std::string bytes_of(const T &v) {
  return std::string(reinterpret_cast<const char *>(&v), sizeof(T));
}
template<typename T> static bool from_bytes(const std::string &b, T &v) {
  if (b.size() != sizeof(T)) return false;
  std::memcpy(&v, b.data(), sizeof(T));
  return true;
}
template<size_t N> static void terminate(char (&s)[N]) { s[N - 1] = 0; }

void Standalone::sync_mark_(char kind, uint32_t key) {
  for (auto &k : this->sync_changed_)
    if (k.first == kind && k.second == key) return;
  if (this->sync_changed_.size() < 64) this->sync_changed_.push_back({kind, key});
}

std::vector<Standalone::SyncKey> Standalone::sync_take_changed() {
  std::lock_guard<std::recursive_mutex> g(this->lock_);
  std::vector<SyncKey> out;
  out.swap(this->sync_changed_);
  return out;
}

std::vector<Standalone::SyncKey> Standalone::sync_all() {
  std::lock_guard<std::recursive_mutex> g(this->lock_);
  std::vector<SyncKey> out{{'S', 0}, {'2', 0}, {'A', 0}, {'P', 0}};
  for (auto &e : this->journal_)
    if (e.id) out.push_back({'J', e.id});
  if (this->curves_ != nullptr)
    for (size_t i = 0; i < JOURNAL_SLOTS; i++)
      if (this->journal_[i].id && this->curves_[i].id == this->journal_[i].id) out.push_back({'C', this->journal_[i].id});
  {  // the grill photo, piece by piece (standalone_photo.cpp); piece 0 alone when there's none
    std::lock_guard<std::mutex> pg(this->photo_lock_);
    const uint32_t pieces = this->pmeta_.id ? (this->pmeta_.size + PHOTO_CHUNK - 1) / PHOTO_CHUNK : 1;
    for (uint32_t i = 0; i < pieces; i++) out.push_back({'G', i});
  }
  return out;
}

bool Standalone::sync_record(char kind, uint32_t key, std::string &out) {
  std::lock_guard<std::recursive_mutex> g(this->lock_);
  switch (kind) {
    case 'S': out = bytes_of(this->s_); return true;
    case '2': out = bytes_of(this->s2_); return true;
    case 'A': out = bytes_of(this->ai_); return true;
    case 'P': {
      if (this->guard_ == nullptr) return false;
      std::unique_lock<std::mutex> gl(this->guard_lock_, std::try_to_lock);
      if (!gl.owns_lock()) {  // being hashed: sent again once it's saved
        this->sync_mark_('P', 0);
        return false;
      }
      out = bytes_of(this->guard_->stored());
      return true;
    }
    case 'J':
      for (auto &e : this->journal_)
        if (e.id == key) { out = bytes_of(e); return true; }
      return false;
    case 'C':
      if (this->curves_ != nullptr)
        for (size_t i = 0; i < JOURNAL_SLOTS; i++)
          if (this->journal_[i].id == key && this->curves_[i].id == key) { out = bytes_of(this->curves_[i]); return true; }
      return false;
    case 'G':
      return this->photo_sync_record_(key, out);
    default:
      return false;
  }
}

void Standalone::sync_apply(char kind, uint32_t key, const std::string &b) {
  std::lock_guard<std::recursive_mutex> g(this->lock_);
  switch (kind) {
    case 'S': {
      Settings v;
      if (!from_bytes(b, v) || v.version != 1) return;
      terminate(v.route); terminate(v.ntfy_server); terminate(v.ntfy_topic); terminate(v.pushover_user);
      terminate(v.pushover_token); terminate(v.telegram_token); terminate(v.telegram_chat); terminate(v.ai_provider);
      terminate(v.ai_model); terminate(v.ai_key);
      this->s_ = v;
      this->save_pending_ = true;
      this->apply_tz_();
      this->wx_fetched_ = 0;  // the location may have changed
      ESP_LOGI(TAG, "Settings taken from the paired unit");
      return;
    }
    case '2': {
      Settings2 v;
      if (!from_bytes(b, v) || v.version != 1) return;
      this->s2_ = v;
      this->save_pending_ = true;
      return;
    }
    case 'A': {
      AiSettings v;
      if (!from_bytes(b, v) || v.version != 1) return;
      if (v.interval_min < 5) v.interval_min = 5;
      this->ai_ = v;
      this->ai_save_ = true;
      return;
    }
    case 'P': {
      pinauth::Stored v;
      if (!from_bytes(b, v) || v.set > 1) return;
      this->sync_pin_ = v;  // taken in the main loop (never waits on a PIN being hashed)
      this->sync_pin_in_ = true;
      return;
    }
    case 'J': {
      int at = -1;
      for (size_t i = 0; i < JOURNAL_SLOTS; i++)
        if (this->journal_[i].id == key && key != 0) at = int(i);
      if (b.empty()) {  // deleted on the paired unit
        if (at >= 0) {
          this->journal_[at] = JEntry{};
          if (this->curves_ != nullptr) this->curves_[at] = JCurve{};
          this->jsync_id_[at] = 0;
          this->journal_dirty_ |= 1u << at;
          this->curve_dirty_ |= 1u << at;
        }
        return;
      }
      JEntry e;
      if (!from_bytes(b, e) || e.id != key || key == 0) return;
      terminate(e.profile); terminate(e.share_id); terminate(e.share_key); terminate(e.notes);
      if (e.share == 3) e.share = 0;
      uint32_t top = 0;
      for (auto &x : this->journal_) top = std::max(top, x.seq);
      if (at < 0) {  // a cook new here: an empty slot, else the oldest
        uint32_t oldest = UINT32_MAX;
        for (size_t i = 0; i < JOURNAL_SLOTS; i++) {
          if (this->journal_[i].id == 0) { at = int(i); break; }
          if (this->journal_[i].seq < oldest) { oldest = this->journal_[i].seq; at = int(i); }
        }
        e.seq = top + 1;
        if (this->curves_ != nullptr) { this->curves_[at] = JCurve{}; this->curve_dirty_ |= 1u << at; }
      } else {
        e.seq = this->journal_[at].seq;  // its place in this unit's order
      }
      this->journal_[at] = e;
      this->jsync_id_[at] = e.id;
      this->journal_dirty_ |= 1u << at;
      return;
    }
    case 'C': {
      if (this->curves_ == nullptr) return;
      JCurve c;
      if (!from_bytes(b, c) || c.id != key || key == 0) return;
      if (c.n > CURVE_LEN) c.n = CURVE_LEN;
      if (c.ne > CURVE_EVENTS) c.ne = CURVE_EVENTS;
      for (size_t i = 0; i < JOURNAL_SLOTS; i++)
        if (this->journal_[i].id == key) {
          this->curves_[i] = c;
          this->curve_dirty_ |= 1u << i;
        }
      return;
    }
    case 'G':
      this->photo_sync_apply_(key, b);
      return;
    default:
      return;
  }
}

// ---------------------------------------------------------------- the time zone (record 'z' on the link)
// Explicit fields, not ESPHome's struct: the two units may run different firmware. 1 byte version, then the two
// offsets and each DST rule (time, day, type, month, week, day of week).

#ifdef USE_TIME_TIMEZONE
static void put_i32(std::string &s, int32_t v) {
  for (int i = 0; i < 4; i++) s.push_back(char(uint32_t(v) >> (8 * i)));
}
static int32_t get_i32(const char *p) {
  uint32_t v = 0;
  for (int i = 0; i < 4; i++) v |= uint32_t(uint8_t(p[i])) << (8 * i);
  return int32_t(v);
}
static void put_rule(std::string &s, const time::DSTRule &r) {
  put_i32(s, r.time_seconds);
  s.push_back(char(r.day & 0xFF));
  s.push_back(char(r.day >> 8));
  s.push_back(char(r.type));
  s.push_back(char(r.month));
  s.push_back(char(r.week));
  s.push_back(char(r.day_of_week));
}
static bool get_rule(const char *p, time::DSTRule &r) {
  r.time_seconds = get_i32(p);
  r.day = uint16_t(uint8_t(p[4]) | (uint8_t(p[5]) << 8));
  const uint8_t type = uint8_t(p[6]);
  r.month = uint8_t(p[7]);
  r.week = uint8_t(p[8]);
  r.day_of_week = uint8_t(p[9]);
  if (type > uint8_t(time::DSTRuleType::DAY_OF_YEAR)) return false;
  r.type = time::DSTRuleType(type);
  if (r.time_seconds < -86400 * 7 || r.time_seconds > 86400 * 7) return false;
  switch (r.type) {
    case time::DSTRuleType::NONE: return true;
    case time::DSTRuleType::MONTH_WEEK_DAY:
      return r.month >= 1 && r.month <= 12 && r.week >= 1 && r.week <= 5 && r.day_of_week <= 6;
    case time::DSTRuleType::JULIAN_NO_LEAP: return r.day >= 1 && r.day <= 365;
    default: return r.day <= 365;
  }
}
static const size_t TZ_REC = 1 + 8 + 2 * 10;
#endif

std::string Standalone::tz_record() const {
#ifdef USE_TIME_TIMEZONE
  const time::ParsedTimezone &tz = time::get_global_tz();
  // All zero: no zone known here (UTC), nothing worth sending.
  if (tz.std_offset_seconds == 0 && tz.dst_offset_seconds == 0 && !tz.has_dst()) return "";
  std::string s(1, char(1));
  put_i32(s, tz.std_offset_seconds);
  put_i32(s, tz.dst_offset_seconds);
  put_rule(s, tz.dst_start);
  put_rule(s, tz.dst_end);
  return s;
#else
  return "";
#endif
}

void Standalone::tz_from_peer(const std::string &b) {
#ifdef USE_TIME_TIMEZONE
  std::lock_guard<std::recursive_mutex> g(this->lock_);
  if (this->s_.tz_set) return;  // a zone set on the device page (shared with the settings) wins
  if (b.size() != TZ_REC || b[0] != 1) return;
  time::ParsedTimezone tz{};
  tz.std_offset_seconds = get_i32(b.data() + 1);
  tz.dst_offset_seconds = get_i32(b.data() + 5);
  if (std::abs(tz.std_offset_seconds) > 15 * 3600 || std::abs(tz.dst_offset_seconds) > 15 * 3600) return;
  if (!get_rule(b.data() + 9, tz.dst_start) || !get_rule(b.data() + 19, tz.dst_end)) return;
  if ((tz.dst_start.type == time::DSTRuleType::NONE) != (tz.dst_end.type == time::DSTRuleType::NONE)) return;
  const time::ParsedTimezone &now = time::get_global_tz();
  if (this->tz_from_peer_ && std::memcmp(&now, &tz, sizeof(tz)) == 0) return;
  time::set_global_tz(tz);
  if (!this->tz_from_peer_) ESP_LOGI(TAG, "Time zone taken from the paired unit (UTC%+d)", int(-tz.std_offset_seconds / 3600));
  this->tz_from_peer_ = true;
#endif
}

void Standalone::sync_loop_() {
  if (!this->sync_pin_in_ || this->guard_ == nullptr) return;
  std::unique_lock<std::mutex> gl(this->guard_lock_, std::try_to_lock);
  if (!gl.owns_lock()) return;  // next loop
  this->sync_pin_in_ = false;
  this->guard_->adopt(this->sync_pin_);
  this->pin_cached_ = this->guard_->pin_set();
  gl.unlock();
  // A PIN set on the paired unit closes this unit's setup window too, as setting it here would.
  if (this->pin_cached_) this->close_prov_ = true;
  this->save_pending_ = true;
  ESP_LOGI(TAG, "PIN taken from the paired unit (%s)", this->pin_cached_ ? "set" : "none");
}

}  // namespace standalone
}  // namespace esphome
