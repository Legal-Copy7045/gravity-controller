// Keeping the cook in step between two paired units (docs/two-units.md).
//
//  - Settings a person changes (food names, targets, weights, probes, switches, timers, ...: every number, select,
//    switch and text on the unit except its own hardware and Wi-Fi ones) are copied to the other unit the moment they
//    change. When the two meet again after being apart, each setting goes the way of its newest change; a setting
//    neither changed goes the way of the unit in charge.
//  - Cook commands (load, start, pause, resume, skip, stop, fuel) given on either unit run on both.
//  - The unit following runs the same cook on the same readings but sends nothing to the grill or to phones
//    (CookAssistant::passive); every 15 s the unit in charge sends its place in the program and the cook, which the
//    other takes if it has drifted.
//  - The device page's own records (notification and AI keys, location, the PIN, the plan, the AI pitmaster, the cook
//    journal with its replays, the grill photo) go the same way: the newest change wins; a cook only one unit has
//    goes to both.
//  - Pairing: the unit that asked to pair joins the other, so the other's cook and settings win that first time.

#include "peer.h"

#include <cstring>
#include <ctime>

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#ifdef USE_PEER_COOK
#include "esphome/components/cook_assistant/cook_assistant.h"
#endif
#ifdef USE_PEER_STANDALONE
#include "esphome/components/standalone/standalone.h"
#endif

namespace esphome {
namespace peer {

static const char *const TAG = "peer.sync";
static const uint32_t SNAPSHOT_EVERY_MS = 15000;
static const size_t MAX_EPOCHS = 128;
static const size_t MAX_RECS = 72;  // 4 records, 24 cooks and 24 replays, 11 pieces of the photo, deleted cooks

struct RecBlob {
  uint32_t n{0};
  char kind[MAX_RECS]{};
  uint32_t key[MAX_RECS]{};
  uint32_t hash[MAX_RECS]{};
  uint32_t epoch[MAX_RECS]{};
};

static uint32_t content_hash(const std::string &b) {
  if (b.empty()) return 0;
  uint32_t h = 2166136261u;
  for (unsigned char c : b) h = (h ^ c) * 16777619u;
  return h ? h : 1;
}

struct EpochBlob {
  uint32_t n{0};
  uint32_t hash[MAX_EPOCHS]{};
  uint32_t epoch[MAX_EPOCHS]{};
};

static uint32_t epoch_now() {
  const time_t t = ::time(nullptr);
  return t > 1600000000 ? uint32_t(t) : 0;  // 0 until the clock is set
}

static void put32(std::string &s, uint32_t v) {
  for (int i = 0; i < 4; i++)
    s.push_back(char(v >> (8 * i)));
}
static uint32_t get32(const char *p) {
  uint32_t v = 0;
  for (int i = 0; i < 4; i++)
    v |= uint32_t(uint8_t(p[i])) << (8 * i);
  return v;
}

void PeerLink::sync_setup_() {
  std::vector<EntityBase *> skip = this->sync_exclude_;
#ifdef USE_PEER_COOK
  if (this->cook_ != nullptr) {
    auto ns = this->cook_->not_synced();
    skip.insert(skip.end(), ns.begin(), ns.end());
  }
#endif
  auto skipped = [&](EntityBase *e) {
    if (e->is_internal())
      return true;
    for (auto *x : skip)
      if (x == e)
        return true;
    return false;
  };
#ifdef USE_NUMBER
  for (auto *e : App.get_numbers())
    if (!skipped(e))
      this->sync_ents_.push_back({e, 'n', e->get_object_id_hash()});
#endif
#ifdef USE_SELECT
  for (auto *e : App.get_selects())
    if (!skipped(e))
      this->sync_ents_.push_back({e, 's', e->get_object_id_hash()});
#endif
#ifdef USE_SWITCH
  for (auto *e : App.get_switches())
    if (!skipped(e))
      this->sync_ents_.push_back({e, 'w', e->get_object_id_hash()});
#endif
#ifdef USE_TEXT
  for (auto *e : App.get_texts())
    if (!skipped(e))
      this->sync_ents_.push_back({e, 't', e->get_object_id_hash()});
#endif
  // When each was last changed survives a restart (a change made while the other unit was away isn't lost to it).
  this->epochs_pref_ = global_preferences->make_preference<EpochBlob>(fnv1_hash("peer_sync_epochs_v1"), true);
  {
    auto *b = new EpochBlob();  // NOLINT (too big for the stack of some tasks)
    if (this->epochs_pref_.load(b))
      for (uint32_t i = 0; i < b->n && i < MAX_EPOCHS; i++)
        for (auto &se : this->sync_ents_)
          if (se.hash == b->hash[i])
            se.changed = b->epoch[i];
    delete b;
  }
  this->recs_pref_ = global_preferences->make_preference<RecBlob>(fnv1_hash("peer_sync_records_v1"), true);
  {
    auto *b = new RecBlob();  // NOLINT
    if (this->recs_pref_.load(b))
      for (uint32_t i = 0; i < b->n && i < MAX_RECS; i++)
        this->recs_.push_back({b->kind[i], b->key[i], b->hash[i], b->epoch[i]});
    delete b;
  }
  // The vector is complete: callbacks can hold an index into it.
  for (size_t i = 0; i < this->sync_ents_.size(); i++) {
    auto &se = this->sync_ents_[i];
    switch (se.kind) {
#ifdef USE_NUMBER
      case 'n':
        static_cast<number::Number *>(se.e)->add_on_state_callback([this, i](float) { this->sync_changed_(this->sync_ents_[i]); });
        break;
#endif
#ifdef USE_SELECT
      case 's':
        static_cast<select::Select *>(se.e)->add_on_state_callback([this, i](size_t) { this->sync_changed_(this->sync_ents_[i]); });
        break;
#endif
#ifdef USE_SWITCH
      case 'w':
        static_cast<switch_::Switch *>(se.e)->add_on_state_callback([this, i](bool) { this->sync_changed_(this->sync_ents_[i]); });
        break;
#endif
#ifdef USE_TEXT
      case 't':
        static_cast<text::Text *>(se.e)->add_on_state_callback([this, i](const std::string &) { this->sync_changed_(this->sync_ents_[i]); });
        break;
#endif
      default:
        break;
    }
  }
  this->on_message('e', [this](const std::string &m) { this->sync_message_(m, false); });
  this->on_message('E', [this](const std::string &m) { this->sync_message_(m, true); });
#ifdef USE_PEER_STANDALONE
  // The time zone of the unit in charge, for one with no zone of its own (the box, when the controller's comes from
  // Home Assistant).
  this->on_message('z', [this](const std::string &m) {
    if (this->standalone_ != nullptr && this->passive())
      this->standalone_->tz_from_peer(m);
  });
#endif
  this->on_message('b', [this](const std::string &m) { this->rec_message_(m, false); });
  this->on_message('B', [this](const std::string &m) { this->rec_message_(m, true); });
#ifdef USE_PEER_COOK
  if (this->cook_ != nullptr) {
    this->cook_->set_passive_check([this]() { return this->passive(); });
    this->cook_->set_command_mirror([this](const std::string &cmd) { this->send('m', cmd); });
    this->on_message('m', [this](const std::string &cmd) { this->cook_->apply_mirrored(cmd); });
    this->on_message('g', [this](const std::string &snap) {
      if (this->passive())
        this->cook_->adopt_program_snapshot(snap);
    });
  }
#endif
  ESP_LOGI(TAG, "%u settings kept in step with a paired unit", unsigned(this->sync_ents_.size()));
}

std::string PeerLink::sync_value_(const SyncEnt &se) const {
  switch (se.kind) {
#ifdef USE_NUMBER
    case 'n': {
      auto *n = static_cast<number::Number *>(se.e);
      if (!n->has_state() || std::isnan(n->state))
        return "";
      char b[24];
      std::snprintf(b, sizeof(b), "%.6g", n->state);
      return b;
    }
#endif
#ifdef USE_SELECT
    case 's': {
      auto *s = static_cast<select::Select *>(se.e);
      return s->has_state() ? std::string(s->current_option().c_str()) : "";
    }
#endif
#ifdef USE_SWITCH
    case 'w':
      return static_cast<switch_::Switch *>(se.e)->state ? "1" : "0";
#endif
#ifdef USE_TEXT
    case 't':
      return static_cast<text::Text *>(se.e)->state;
#endif
    default:
      return "";
  }
}

void PeerLink::sync_changed_(SyncEnt &se) {
  if (this->applying_remote_)
    return;  // a value the other unit sent: not sent back
  se.changed = epoch_now();
  this->epochs_dirty_ = true;
  std::string m(1, se.kind);
  put32(m, se.hash);
  put32(m, se.changed);
  m += this->sync_value_(se);
  this->send('e', m);
}

void PeerLink::sync_apply_(SyncEnt &se, const std::string &v) {
  if (v == this->sync_value_(se))
    return;
  this->applying_remote_ = true;
  switch (se.kind) {
#ifdef USE_NUMBER
    case 'n': {
      if (v.empty())
        break;
      auto call = static_cast<number::Number *>(se.e)->make_call();
      call.set_value(float(std::atof(v.c_str())));
      call.perform();
      break;
    }
#endif
#ifdef USE_SELECT
    case 's': {
      if (v.empty())
        break;
      auto call = static_cast<select::Select *>(se.e)->make_call();
      call.set_option(v);
      call.perform();
      break;
    }
#endif
#ifdef USE_SWITCH
    case 'w':
      if (v == "1")
        static_cast<switch_::Switch *>(se.e)->turn_on();
      else
        static_cast<switch_::Switch *>(se.e)->turn_off();
      break;
#endif
#ifdef USE_TEXT
    case 't': {
      auto call = static_cast<text::Text *>(se.e)->make_call();
      call.set_value(v);
      call.perform();
      break;
    }
#endif
    default:
      break;
  }
  this->applying_remote_ = false;
}

void PeerLink::sync_message_(const std::string &m, bool snapshot) {
  if (m.size() < 9)
    return;
  const char kind = m[0];
  const uint32_t hash = get32(m.data() + 1), epoch = get32(m.data() + 5);
  const std::string v = m.substr(9);
  for (auto &se : this->sync_ents_) {
    if (se.hash != hash || se.kind != kind)
      continue;
    // A change made just now always counts. After being apart: the newer change; neither changed it since they
    // last met (or no clock): the unit in charge.
    RecordInputs in;
    in.snapshot = snapshot;
    in.known_here = true;
    in.local_epoch = se.changed;
    in.remote_epoch = epoch;
    in.this_follows = this->passive();
    const bool take = take_record(in);
    if (take) {
      this->sync_apply_(se, v);
      if (se.changed != epoch) {
        se.changed = epoch;
        this->epochs_dirty_ = true;
      }
    }
    return;
  }
}

void PeerLink::sync_connected_() {
  // Everything this unit holds, with when it last changed; the other unit keeps what's newer.
  size_t sent = 0;
  for (auto &se : this->sync_ents_) {
    std::string m(1, se.kind);
    put32(m, se.hash);
    put32(m, se.changed);
    m += this->sync_value_(se);
    if (this->send('E', m))
      sent++;
  }
  this->snapshot_at_ = 0;  // the cook's place goes next (sync_loop_)
  this->tz_at_ = 0;  // and the time zone
#ifdef USE_PEER_STANDALONE
  if (this->standalone_ != nullptr) {
    this->rec_out_.clear();
    for (auto &k : this->standalone_->sync_all())
      this->rec_out_.push_back({k.first, k.second, true});
    for (auto &r : this->recs_)  // cooks deleted here, so the other unit doesn't bring them back
      if (r.hash == 0 && r.changed != 0) this->rec_out_.push_back({r.kind, r.key, true});
  }
#endif
  ESP_LOGI(TAG, "Sent %u settings to the paired unit", unsigned(sent));
}

void PeerLink::sync_loop_(uint32_t now) {
  this->rec_loop_(this->peer_online());
#ifdef USE_PEER_COOK
  if (this->cook_ != nullptr && this->peer_online() && !this->passive() &&
      (this->snapshot_at_ == 0 || now - this->snapshot_at_ >= SNAPSHOT_EVERY_MS)) {
    this->snapshot_at_ = now ? now : 1;
    this->send('g', this->cook_->program_snapshot());
  }
#endif
#ifdef USE_PEER_STANDALONE
  // The time zone, every 15 s like the cook's place (30 bytes; the other unit takes it only when it differs).
  if (this->standalone_ != nullptr && this->peer_online() && !this->passive() &&
      (this->tz_at_ == 0 || now - this->tz_at_ >= SNAPSHOT_EVERY_MS)) {
    this->tz_at_ = now ? now : 1;
    const std::string z = this->standalone_->tz_record();
    if (!z.empty())
      this->send('z', z);
  }
#endif
  if (this->epochs_dirty_ && now - this->epochs_saved_at_ > 30000) {
    this->epochs_saved_at_ = now;
    this->sync_save_epochs_();
  }
}

void PeerLink::sync_save_epochs_() {
  this->epochs_dirty_ = false;
  auto *b = new EpochBlob();  // NOLINT
  for (auto &se : this->sync_ents_)
    if (se.changed != 0 && b->n < MAX_EPOCHS) {
      b->hash[b->n] = se.hash;
      b->epoch[b->n] = se.changed;
      b->n++;
    }
  this->epochs_pref_.save(b);
  delete b;
  auto *r = new RecBlob();  // NOLINT
  for (auto &x : this->recs_)
    if (r->n < MAX_RECS) {
      r->kind[r->n] = x.kind;
      r->key[r->n] = x.key;
      r->hash[r->n] = x.hash;
      r->epoch[r->n] = x.changed;
      r->n++;
    }
  this->recs_pref_.save(r);
  delete r;
}

void PeerLink::sync_joined_() {
  // Joining the other unit: everything here counts as older than what it has (a cook only this unit has stays).
  for (auto &se : this->sync_ents_)
    se.changed = 0;
  for (auto &r : this->recs_)
    if (r.kind != 'J' && r.kind != 'C') r.changed = 0;
  this->epochs_dirty_ = true;
}

PeerLink::SyncRec *PeerLink::rec_(char kind, uint32_t key, bool make) {
  for (auto &r : this->recs_)
    if (r.kind == kind && r.key == key) return &r;
  if (!make) return nullptr;
  if (this->recs_.size() >= MAX_RECS) {  // make room: the oldest deleted cook, else the oldest replay or cook
    size_t drop = 0;
    uint32_t best = UINT32_MAX;
    for (size_t i = 0; i < this->recs_.size(); i++) {
      auto &r = this->recs_[i];
      if (r.kind != 'J' && r.kind != 'C') continue;
      const uint32_t score = (r.hash == 0 ? 0 : 0x80000000u) | (r.changed >> 1);
      if (score < best) { best = score; drop = i; }
    }
    this->recs_.erase(this->recs_.begin() + drop);
  }
  this->recs_.push_back({kind, key, 0, 0});
  return &this->recs_.back();
}

void PeerLink::rec_loop_(bool online) {
#ifdef USE_PEER_STANDALONE
  if (this->standalone_ == nullptr) return;
  // What changed on this unit: note when (the newest wins after time apart) and send it if the other is here.
  for (auto &k : this->standalone_->sync_take_changed()) {
    std::string b;
    const bool here = this->standalone_->sync_record(k.first, k.second, b);
    if (!here && k.first != 'J' && k.first != 'C') continue;  // (the PIN being hashed: marked again)
    const uint32_t h = here ? content_hash(b) : 0;
    // A cook deleted here that this unit never recorded (filed before it was paired): a deletion record all the same,
    // so the other unit drops its copy too.
    const bool journal = k.first == 'J' || k.first == 'C';
    const bool fresh = !here && journal && this->rec_(k.first, k.second, false) == nullptr;
    SyncRec *r = this->rec_(k.first, k.second, here || fresh);
    if (r == nullptr || (r->hash == h && !fresh)) continue;  // unchanged, or just taken from the other unit
    r->hash = h;
    r->changed = epoch_now();
    this->epochs_dirty_ = true;
    if (online) this->rec_out_.push_back({k.first, k.second, false});
  }
  if (!online) {
    this->rec_out_.clear();
    return;
  }
  // Sent a few at a time: a full journal with its replays is about 40 KB.
  while (!this->rec_out_.empty() && this->tx_backlog_() < 8192) {
    const RecOut o = this->rec_out_.front();
    this->rec_out_.erase(this->rec_out_.begin());
    std::string b;
    const bool here = this->standalone_->sync_record(o.kind, o.key, b);
    SyncRec *r = this->rec_(o.kind, o.key, false);
    if (!here && (o.kind != 'J' && o.kind != 'C')) continue;
    if (!here && (r == nullptr || r->hash != 0)) continue;  // gone, but not by a deletion this unit knows about
    std::string m(1, o.kind);
    put32(m, o.key);
    put32(m, r != nullptr ? r->changed : 0);
    m += b;
    this->send(o.snapshot ? 'B' : 'b', m);
  }
#endif
}

void PeerLink::rec_message_(const std::string &m, bool snapshot) {
#ifdef USE_PEER_STANDALONE
  if (this->standalone_ == nullptr || m.size() < 9) return;
  const char kind = m[0];
  if (std::strchr("S2APJCG", kind) == nullptr) return;
  const uint32_t key = get32(m.data() + 1), epoch = get32(m.data() + 5);
  const std::string b = m.substr(9);
  const bool journal = kind == 'J' || kind == 'C';
  SyncRec *r = this->rec_(kind, key, false);
  RecordInputs in;
  in.snapshot = snapshot;
  in.journal = journal;
  in.known_here = r != nullptr;
  in.local_epoch = r != nullptr ? r->changed : 0;
  in.remote_epoch = epoch;
  in.remote_empty = b.empty();
  in.this_follows = this->passive();
  if (!take_record(in)) return;
  if (r == nullptr) r = this->rec_(kind, key, true);
  const uint32_t h = content_hash(b);
  if (r->hash != h || (r->hash == 0 && b.empty() && journal)) {
    r->hash = h;
    this->standalone_->sync_apply(kind, key, b);
  }
  r->changed = epoch;
  this->epochs_dirty_ = true;
#endif
}

}  // namespace peer
}  // namespace esphome
