// What a paired unit (components/peer, docs/two-units.md) keeps the same as this one: the settings, the PIN, the plan,
// the AI pitmaster, the cook journal with its replays and the grill photo. The two units belong to the same household; the bytes go
// only over the paired link (sealed: ChaCha20 + HMAC, a key made at pairing). They are records, never code: each is
// checked for its size and version before it is used.

#include "standalone.h"

#include <cstring>

#include "esphome/core/log.h"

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
