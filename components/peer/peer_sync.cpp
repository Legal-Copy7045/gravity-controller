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

namespace esphome {
namespace peer {

static const char *const TAG = "peer.sync";
static const uint32_t SNAPSHOT_EVERY_MS = 15000;
static const size_t MAX_EPOCHS = 128;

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
    const bool take = !snapshot || epoch > se.changed || (epoch == se.changed && this->passive());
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
  ESP_LOGI(TAG, "Sent %u settings to the paired unit", unsigned(sent));
}

void PeerLink::sync_loop_(uint32_t now) {
#ifdef USE_PEER_COOK
  if (this->cook_ != nullptr && this->peer_online() && !this->passive() &&
      (this->snapshot_at_ == 0 || now - this->snapshot_at_ >= SNAPSHOT_EVERY_MS)) {
    this->snapshot_at_ = now ? now : 1;
    this->send('g', this->cook_->program_snapshot());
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
}

}  // namespace peer
}  // namespace esphome
