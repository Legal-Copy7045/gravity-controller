// The device page's Setup > Second unit card: what this unit is, what it's paired with, what it found on the
// network, Pair (the other unit then shows a code and asks for Allow there), the Allow / Refuse for a request from
// another unit (with the code both show), Forget, and Look (an address to try when mDNS finds nothing).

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
  o += ",\"companion\":";  // the companion box: the grill only through the paired controller
  o += this->companion_() ? "true" : "false";
  o += ",\"address\":";  // typed under Setup > Second unit ("" = none)
  json_str(o, this->addr_.typed);
  o += ",\"last_address\":";  // where the paired unit last answered
  json_str(o, this->addr_.last);
  o += ",\"status\":";
  json_str(o, this->status_);
  o += ",\"result\":";
  json_str(o, this->pair_result_);
  o += ",\"asking\":";
  bool asked = false;
  for (auto &c : this->conns_)
    if (c.stage == Stage::PAIR_KEYED && !asked) {
      asked = true;
      o += "{\"name\":";
      json_str(o, c.peer_name);
      char code[8];
      std::snprintf(code, sizeof(code), "%06u", unsigned(c.code));
      o += ",\"code\":";
      json_str(o, code);
      o += '}';
    }
  if (!asked)
    o += "null";
  o += ",\"requests\":[";
  bool first_r = true;
  for (auto &r : this->requests()) {
    if (!first_r) o += ',';
    first_r = false;
    o += "{\"id\":";
    json_str(o, hex_id(r.id));
    o += ",\"name\":";
    json_str(o, r.name);
    char code[8];
    std::snprintf(code, sizeof(code), "%06u", unsigned(r.code));
    o += ",\"code\":";
    json_str(o, code);
    o += ",\"req\":";
    o += std::to_string(r.req);
    o += ",\"replaces\":";
    o += r.replaces ? "true" : "false";
    o += '}';
  }
  o += "],\"found\":[";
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
  h.request = [this](const std::string &action, const std::string &id, const std::string &req) -> std::string {
    if (action != "pair" && action != "allow" && action != "refuse" && action != "forget" && action != "look")
      return "unknown action";
    // Look: id carries the typed address (checked again by set_typed_address in loop()).
    if (action == "look" && !id.empty() && !typed_home_v4(id))
      return "type the other unit's IPv4 address on your home network, like 192.168.1.20";
    if (action != "forget" && action != "look" && (id.size() != 16 || id.find_first_not_of("0123456789abcdef") != std::string::npos))
      return "pick a unit";
    // Allow and Refuse name the request by its number too: another request claiming the same unit can't take it.
    if ((action == "allow" || action == "refuse") &&
        (req.empty() || req.size() > 9 || req.find_first_not_of("0123456789") != std::string::npos))
      return "that request has gone: ask again from the other unit";
    std::lock_guard<std::mutex> g(this->web_lock_);
    if (this->web_req_set_) return "busy: try again in a moment";
    this->web_action_ = action;
    this->web_id_ = id;
    this->web_req_num_ = req.empty() ? 0 : uint32_t(std::strtoul(req.c_str(), nullptr, 10));
    this->web_req_set_ = true;
    return "";
  };
  this->standalone_->set_peer_hooks(std::move(h));
#endif
}

void PeerLink::web_loop_(uint32_t now) {
#ifdef USE_PEER_STANDALONE
  if (this->standalone_ == nullptr) return;
  std::string action, id;
  uint32_t req = 0;
  {
    std::lock_guard<std::mutex> g(this->web_lock_);
    if (this->web_req_set_) {
      action.swap(this->web_action_);
      id.swap(this->web_id_);
      req = this->web_req_num_;
      this->web_req_set_ = false;
    }
  }
  bool changed = !action.empty();
  const uint64_t who = id.empty() || action == "look" ? 0 : std::strtoull(id.c_str(), nullptr, 16);
  std::string why;
  if (action == "pair") {
    why = this->pair(who);
  } else if (action == "allow" || action == "refuse") {
    why = this->answer(who, req, action == "allow");
  } else if (action == "forget") {
    this->forget();
  } else if (action == "look") {
    why = this->set_typed_address(id);
  }
  if (!why.empty()) this->pair_result_ = why;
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
