#pragma once
// Two smoker units on one grill (docs/two-units.md): each is a whole controller on its own; when both are on the
// home network they find each other (mDNS, "_smokerpeer._tcp"), and once paired (Pair on one, Allow on the other) they share the cook and
// pass the grill's one Bluetooth connection between them. The crypto, framing and the "who holds the grill" rule are
// in peer_core.h.

#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/preferences.h"

#include "peer_core.h"

#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif

namespace esphome {
namespace gravity980 {
class Gravity980Component;
}
namespace standalone {
class Standalone;
}
namespace cook_assistant {
class CookAssistant;
}
class EntityBase;
namespace peer {

/// Where the other unit was, or where to look for it (kept in flash).
struct Addresses {
  uint32_t version{1};
  char typed[16]{};  // typed on the page: "" = none
  char last[16]{};   // the paired unit's last working address
};

struct Paired {
  uint32_t version{1};
  uint64_t peer_id{0};  // 0 = not paired
  uint8_t key[32]{};
  char peer_name[32]{};
};

/// A pairing request waiting for a person on this unit to allow it (the same code shows on both units).
struct Request {
  uint64_t id;
  std::string name;
  uint32_t code;      // six digits
  uint32_t req;       // this request's number: answer() takes it back
  bool replaces;      // allowing it replaces the pairing this unit has now
};

/// A unit seen on the network that isn't paired with this one (offered for pairing).
struct Found {
  uint64_t id;
  std::string name;
  bool paired_elsewhere;  // it says it's paired with another unit
};

class PeerLink : public Component {
 public:
  // --- configuration ---
  void set_grill(gravity980::Gravity980Component *g) { this->grill_ = g; }
  void set_standalone(standalone::Standalone *s) { this->standalone_ = s; }
  void set_cook_assistant(cook_assistant::CookAssistant *c) { this->cook_ = c; }
  /// An entity that belongs to this unit alone (its own hardware or Wi-Fi settings): never copied.
  void add_sync_exclude(EntityBase *e) { this->sync_exclude_.push_back(e); }
  void set_unit_name(const std::string &n) { this->name_ = n; }
  void set_prefer_grill_link(bool p) { this->prefer_ = p; }
  void set_port(uint16_t p) { this->port_ = p; }
  void add_peer_host(const std::string &h, uint16_t port) { this->static_hosts_.push_back({h, port}); }
  /// The port a typed or remembered address is tried on (the other unit's peer port: 6981 on every board).
  void set_address_port(uint16_t p) { this->address_port_ = p; }
  /// Tests: forget the configured addresses (peer_hosts), as if only mDNS and a typed address were there.
  void clear_peer_hosts() { this->static_hosts_.clear(); }
#ifdef USE_TEXT_SENSOR
  void set_status_text_sensor(text_sensor::TextSensor *t) { this->status_ts_ = t; }
#endif
  /// Something the unit holding the grill is in the middle of (a program step changing the pit): no hand-over now.
  void set_busy_check(std::function<bool()> f) { this->busy_ = std::move(f); }

  // --- ESPHome ---
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }

  // --- state ---
  uint64_t unit_id() const { return this->id_; }
  const std::string &unit_name() const { return this->name_; }
  bool paired() const { return this->paired_.peer_id != 0; }
  std::string paired_name() const { return this->paired_.peer_name; }
  /// The paired unit is connected and talking.
  bool peer_online() const;
  /// The paired unit holds the grill and this one reads through it.
  bool following() const;
  /// The other unit is in charge of the cook right now: this one sends nothing to the grill or to phones.
  bool passive() const;
  /// One line for the pages and the screen ("Paired with Garage controller · it holds the grill").
  const std::string &status() const { return this->status_; }
  /// Units on the network that could be paired.
  std::vector<Found> found() const;

  // --- actions (the pages and the screen) ---
  /// Ask a unit from found() to pair. The other unit shows a six-digit code and waits for a tap on Allow there; this
  /// one shows the same code (status()). Returns "" when asked (the outcome shows in status()), else why not.
  std::string pair(uint64_t id);
  /// Pairing requests waiting for Allow on this unit.
  std::vector<Request> requests() const;
  /// Allow (or refuse) a waiting request. Returns "" when done, else why not.
  std::string answer(uint64_t id, uint32_t req, bool allow);
  /// Forget the pairing (both units forget it when they can reach each other).
  void forget();
  /// The last pairing's outcome ("" while none): for the screen's prompt.
  const std::string &pair_result() const { return this->pair_result_; }
  /// Where to look for the other unit when mDNS finds nothing (Setup > Second unit): a home-network IPv4 address,
  /// kept in flash and tried every round; "" stops looking there. Returns why it wasn't taken, or "".
  std::string set_typed_address(const std::string &a);
  const char *typed_address() const { return this->addr_.typed; }
  /// The paired unit's last working address (kept in flash, tried every round while it's away).
  const char *last_address() const { return this->addr_.last; }

  // --- messages for the cook-state sync (sync.h) ---
  /// Send to the paired unit (false when it isn't connected). type: one byte, not one of the link's own.
  bool send(char type, const std::string &payload);
  void on_message(char type, std::function<void(const std::string &)> cb) { this->handlers_[type] = std::move(cb); }
  /// Called when the paired unit connects (send it what it may have missed).
  void on_peer_connected(std::function<void()> cb) { this->connected_cbs_.push_back(std::move(cb)); }

 protected:
  // AUTH: the hello carried the pairing's hint; READY only once a frame sealed with the pairing key has checked out.
  // PAIR_REVEAL: the asked unit has a request's commitment and sent its key; it waits for the asking unit's key.
  enum class Stage : uint8_t { CONNECTING, HELLO, OPEN, PAIR_SENT, PAIR_KEYED, PAIR_REVEAL, PAIR_ANSWER, AUTH, READY, CLOSED };
  struct Conn {
    int fd{-1};
    bool dialed{false};
    std::string addr;  // "ip:port" for dialed connections
    std::string ip;    // the other end's address (either way)
    Stage stage{Stage::CONNECTING};
    uint32_t since{0}, last_rx{0}, last_tx{0};
    uint32_t last_auth{0};  // the last frame that checked out under the channel's key (READY: what keeps it online)
    FrameReader rx;
    std::vector<uint8_t> tx;
    Nonce my_nonce{}, peer_nonce{};
    uint64_t peer_id{0};
    std::string peer_name;
    bool peer_prefers{false}, peer_has_link{false}, peer_busy{false}, peer_in_range{false}, peer_paired_other{false};
    uint8_t peer_hint[8]{};
    Channel ch;
    uint8_t eph_priv[32]{}, eph_pub[32]{};
    Key pair_key{};   // while pairing: the key both derived (kept once the pairing is allowed)
    uint32_t code{0}; // while pairing: the six-digit code both units show
    Key commit{};     // the asked unit: the asking unit's commitment to its key
    uint32_t req{0};  // the asked unit: this request's number (Allow names it, not just the claimed unit id)
  };

  void listen_();
  void accept_();
  void dial_(const std::string &ip, uint16_t port);
  void service_(Conn &c);
  void close_(Conn &c, const char *why);
  void handle_(Conn &c, const std::vector<uint8_t> &body);
  void handle_sealed_(Conn &c, const std::string &m);
  void send_raw_(Conn &c, const std::vector<uint8_t> &body);
  void send_sealed_(Conn &c, const std::string &m);
  void send_hello_(Conn &c);
  void heartbeat_(Conn &c);
  void hint_(uint8_t out[8]) const;
  void decide_(uint32_t now);
  void set_status_(const std::string &s);
  void update_status_();
  void save_paired_(uint64_t id, const Key &k, const std::string &name);
  void authed_(Conn &c);
  void make_room_();
  Conn *ready_();

  gravity980::Gravity980Component *grill_{nullptr};
  standalone::Standalone *standalone_{nullptr};
  std::string name_{"Smoker"};
  bool prefer_{false};
  uint16_t port_{6981};
  struct Host {
    std::string host;
    uint16_t port;
  };
  std::vector<Host> static_hosts_;
  uint16_t address_port_{6981};
  Addresses addr_{};
  ESPPreferenceObject addr_pref_;
  void remember_address_(Conn &c);
  std::map<std::string, uint32_t> dial_at_;  // when each address was last tried
  std::function<bool()> busy_;

  uint64_t id_{0};
  ESPPreferenceObject pref_;
  Paired paired_{};
  int listen_fd_{-1};
  uint32_t listen_at_{0};
  std::vector<Conn> conns_;
  uint32_t decided_at_{0};
  uint32_t peer_up_since_{0}, neither_since_{0}, released_at_{0};
  bool released_{false};
  uint32_t pair_attempt_at_{0};
  uint32_t req_seq_{0};
  std::string status_, pair_result_;
  std::map<char, std::function<void(const std::string &)>> handlers_;
  std::vector<std::function<void()>> connected_cbs_;
  bool was_online_{false};
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *status_ts_{nullptr};
#endif

  // Work off the main loop (mDNS lookups): results picked up by loop().
  std::mutex work_lock_;
  std::vector<Host> discovered_;
#ifdef USE_ESP32
  static void worker_(void *arg);
#endif

  // ---- keeping the cook in step (peer_sync.cpp) ----
  struct SyncEnt {
    EntityBase *e;
    char kind;  // 'n' number, 's' select, 'w' switch, 't' text
    uint32_t hash;
    uint32_t changed{0};  // epoch of the last change made on this unit or taken from the other (0 = never)
  };
  void sync_setup_();
  void sync_loop_(uint32_t now);
  void sync_connected_();
  void sync_changed_(SyncEnt &se);
  std::string sync_value_(const SyncEnt &se) const;
  void sync_apply_(SyncEnt &se, const std::string &v);
  void sync_message_(const std::string &m, bool snapshot);
  bool i_lead_ties_() const;
  /// This unit is a companion: it never holds the grill link (gravity980 companion: true).
  bool companion_() const;
  void sync_save_epochs_();
  void sync_joined_();
  // The device page's Setup > Second unit card (peer_web.cpp): a copy of the state for the page's task, and the
  // page's request, taken in loop().
  void web_setup_();
  void web_loop_(uint32_t now);
  std::string web_json_() const;
  std::mutex web_lock_;
  std::string web_status_{"{}"};
  bool web_req_set_{false};
  std::string web_action_, web_id_;
  uint32_t web_req_num_{0};
  uint32_t web_at_{0};
  // The device page's own records (standalone): settings, PIN, plan, AI pitmaster, the journal and its replays.
  struct SyncRec {
    char kind;
    uint32_t key;
    uint32_t hash{0};     // of the bytes last sent or taken (0: deleted)
    uint32_t changed{0};  // epoch, as for SyncEnt
  };
  struct RecOut {
    char kind;
    uint32_t key;
    bool snapshot;
  };
  SyncRec *rec_(char kind, uint32_t key, bool make);
  void rec_loop_(bool online);
  void rec_message_(const std::string &m, bool snapshot);
  size_t tx_backlog_();
  std::vector<SyncRec> recs_;
  std::vector<RecOut> rec_out_;
  ESPPreferenceObject recs_pref_;
  cook_assistant::CookAssistant *cook_{nullptr};
  std::vector<EntityBase *> sync_exclude_;
  std::vector<SyncEnt> sync_ents_;
  bool applying_remote_{false};
  bool epochs_dirty_{false};
  uint32_t epochs_saved_at_{0}, snapshot_at_{0}, tz_at_{0};
  ESPPreferenceObject epochs_pref_;
};

}  // namespace peer
}  // namespace esphome
