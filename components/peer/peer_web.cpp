// The device page's Setup > Second unit card: what this unit is, what it's paired with, what it found on the
// network, and the one-tap Pair (with the other unit's PIN, when it has one) and Forget.

#include "peer.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "esphome/core/log.h"

#ifdef USE_PEER_STANDALONE
#include "esphome/components/standalone/standalone.h"
#endif

namespace esphome {
namespace peer {

static void json_str(std::string &o, const std::string &s) {
  o += '"';
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
    else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
    else o += char(c);
  }
  o += '"';
}

static std::string hex_id(uint64_t v) {
  char b[20];
  std::snprintf(b, sizeof(b), "%016llx", static_cast<unsigned long long>(v));
  return b;
}

std::string PeerLink::web_json_() const {
  std::string o = "{\"name\":";
  json_str(o, this->name_);
  o += ",\"paired\":";
  o += this->paired() ? "true" : "false";
  o += ",\"paired_name\":";
  json_str(o, this->paired_name());
  o += ",\"online\":";
  o += this->peer_online() ? "true" : "false";
  o += ",\"following\":";
  o += this->following() ? "true" : "false";
  o += ",\"status\":";
  json_str(o, this->status_);
  o += ",\"result\":";
  json_str(o, this->pair_result_);
  o += ",\"found\":[";
  bool first = true;
  for (auto &f : this->found()) {
    if (!first) o += ',';
    first = false;
    o += "{\"id\":";
    json_str(o, hex_id(f.id));
    o += ",\"name\":";
    json_str(o, f.name);
    o += ",\"paired_elsewhere\":";
    o += f.paired_elsewhere ? "true" : "false";
    o += '}';
  }
  o += "]}";
  return o;
}

void PeerLink::web_setup_() {
#ifdef USE_PEER_STANDALONE
  if (this->standalone_ == nullptr) return;
  standalone::Standalone::PeerHooks h;
  h.status = [this]() {
    std::lock_guard<std::mutex> g(this->web_lock_);
    return this->web_status_;
  };
  h.request = [this](const std::string &action, const std::string &id, const std::string &pin) -> std::string {
    if (action != "pair" && action != "forget") return "unknown action";
    if (action == "pair" && (id.size() != 16 || id.find_first_not_of("0123456789abcdef") != std::string::npos))
      return "pick a unit to pair with";
    if (pin.size() > 32) return "PIN too long";
    std::lock_guard<std::mutex> g(this->web_lock_);
    if (this->web_req_set_) return "busy: try again in a moment";
    this->web_action_ = action;
    this->web_id_ = id;
    this->web_pin_ = pin;
    this->web_req_set_ = true;
    return "";
  };
  this->standalone_->set_peer_hooks(std::move(h));
#endif
}

void PeerLink::web_loop_(uint32_t now) {
#ifdef USE_PEER_STANDALONE
  if (this->standalone_ == nullptr) return;
  std::string action, id, pin;
  {
    std::lock_guard<std::mutex> g(this->web_lock_);
    if (this->web_req_set_) {
      action.swap(this->web_action_);
      id.swap(this->web_id_);
      pin.swap(this->web_pin_);
      std::fill(this->web_pin_.begin(), this->web_pin_.end(), '\0');
      this->web_req_set_ = false;
    }
  }
  bool changed = !action.empty();
  if (action == "pair") {
    std::string why = this->pair(std::strtoull(id.c_str(), nullptr, 16), pin);
    if (!why.empty()) this->pair_result_ = why;
  } else if (action == "forget") {
    this->forget();
  }
  std::fill(pin.begin(), pin.end(), '\0');
  if (changed || this->web_at_ == 0 || now - this->web_at_ >= 1000) {
    this->web_at_ = now ? now : 1;
    std::string j = this->web_json_();
    std::lock_guard<std::mutex> g(this->web_lock_);
    this->web_status_.swap(j);
  }
#endif
}

}  // namespace peer
}  // namespace esphome
