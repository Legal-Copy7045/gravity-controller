#include "peer.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#include "esphome/components/gravity980/gravity980.h"
#ifdef USE_PEER_STANDALONE
#include "esphome/components/standalone/standalone.h"
#endif
#include "sha256.h"

#ifdef USE_ESP32
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#ifdef USE_MDNS
#include <mdns.h>
#endif
#endif

namespace esphome {
namespace peer {

static const char *const TAG = "peer";

static std::string six(uint32_t code) {
  char b[8];
  snprintf(b, sizeof(b), "%06u", unsigned(code % 1000000));
  return b;
}

static const uint32_t HEARTBEAT_MS = 1000;
static const uint32_t OFFLINE_MS = 8000;      // nothing from the paired unit this long: it's gone
static const uint32_t HELLO_TIMEOUT_MS = 10000;
static const uint32_t OPEN_IDLE_MS = 30000;   // an unpaired unit that stopped talking
static const uint32_t DIAL_EVERY_MS = 10000;
static const uint32_t PAIR_EVERY_MS = 3000;   // pairing requests (each costs a key exchange)
static const uint32_t ALLOW_MS = 90000;       // a pairing request waits this long for a tap on Allow
static const size_t MAX_CONNS = 4;

// Frame types before the channel is up: 'H' hello, 'A' pairing request (a commitment to the asking unit's key),
// 'B' pairing answer (the asked unit's key), 'R' the asking unit's key, 'N' request not taken (busy), 'p' keep-alive.
// Inside the channel (first byte): 'h' heartbeat, 's' grill status, 'c' grill command, 'a' why a forwarded command
// wasn't sent, 'r' releasing the grill, 'k' pairing allowed, 'n' pairing refused, 'x' forget. Other types belong to
// the cook-state sync.
// Pairing: the asked unit shows a six-digit code from the exchanged key and waits for a person to tap Allow there;
// the asking unit shows the same code. The asking unit's key is committed before it sees the other's, so a unit in
// between can't try keys until the codes match: the codes would differ. One request waits at a time, Allow and Refuse
// name it by its number, and nothing is shared until Allow.

void PeerLink::setup() {
  uint8_t mac[6] = {0};
  get_mac_address_raw(mac);
  uint64_t m = 0;
  for (uint8_t b : mac)
    m = (m << 8) | b;
  // The MAC is unique on real boards; the name keeps two host builds (tests) apart.
  this->id_ = (uint64_t(fnv1_hash(App.get_name())) << 32) ^ m;
  this->pref_ = global_preferences->make_preference<Paired>(fnv1_hash("peer_paired_v1"), true);
  Paired p{};
  if (this->pref_.load(&p) && p.version == 1)
    this->paired_ = p;
  this->paired_.peer_name[sizeof(this->paired_.peer_name) - 1] = 0;
  this->addr_pref_ = global_preferences->make_preference<Addresses>(fnv1_hash("peer_addresses_v1"), true);
  Addresses ad{};
  if (this->addr_pref_.load(&ad) && ad.version == 1) {
    ad.typed[sizeof(ad.typed) - 1] = ad.last[sizeof(ad.last) - 1] = 0;
    this->addr_ = ad;
  }
  this->web_setup_();
  if (this->grill_ != nullptr) {
    // The unit holding the grill passes every status on; commands from this unit go to the one holding it.
    this->grill_->add_on_status_callback([this](const gravity980::Status &s) {
      if (!this->grill_->has_own_link() || s.raw_len == 0)
        return;
      std::string m(1, 's');
      m.append(reinterpret_cast<const char *>(s.raw), s.raw_len);
      Conn *c = this->ready_();
      if (c != nullptr)
        this->send_sealed_(*c, m);
    });
    this->grill_->set_peer_forward([this](uint8_t kind, uint16_t a, uint16_t b) {
      Conn *c = this->ready_();
      if (c == nullptr)
        return false;
      std::string m(1, 'c');
      m.push_back(char(kind));
      m.push_back(char(a & 0xFF));
      m.push_back(char(a >> 8));
      m.push_back(char(b & 0xFF));
      m.push_back(char(b >> 8));
      this->send_sealed_(*c, m);
      return true;
    });
  }
#ifdef USE_ESP32
  xTaskCreate(PeerLink::worker_, "peer", 6144, this, 1, nullptr);
#endif
  this->sync_setup_();
  this->update_status_();
}

void PeerLink::dump_config() {
  ESP_LOGCONFIG(TAG, "Paired units:\n  This unit: %s (%s)\n  Port: %u\n  Paired with: %s", this->name_.c_str(),
                this->prefer_ ? "holds the grill when it can" : "hands the grill back", this->port_,
                this->paired() ? this->paired_.peer_name : "nobody");
}

// ---------------------------------------------------------------- the worker (mDNS)

#ifdef USE_ESP32
void PeerLink::worker_(void *arg) {
  auto *self = static_cast<PeerLink *>(arg);
  uint32_t looked = 0, said = 0;
  std::string last_seen = "-";
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
#ifdef USE_MDNS
    // Look for the other unit: every 5 s while it isn't connected, every minute otherwise.
    const uint32_t every = self->peer_online() ? 60000 : 5000;
    if (looked == 0 || millis() - looked >= every) {
      looked = millis();
      mdns_result_t *res = nullptr;
      std::vector<Host> hosts;
      int answers = 0;
      const esp_err_t q = mdns_query_ptr("_smokerpeer", "_tcp", 2500, 6, &res);
      if (q == ESP_OK) {
        for (mdns_result_t *r = res; r != nullptr; r = r->next) {
          answers++;
          for (mdns_ip_addr_t *a = r->addr; a != nullptr; a = a->next) {
            if (a->addr.type != ESP_IPADDR_TYPE_V4)
              continue;
            char ip[16];
            const uint32_t v = a->addr.u_addr.ip4.addr;
            // Anyone on the network can answer mDNS: only home-network addresses are called, and only a few.
            if (!home_v4(v & 0xFF, (v >> 8) & 0xFF) || hosts.size() >= 8)
              continue;
            snprintf(ip, sizeof(ip), "%u.%u.%u.%u", unsigned(v & 0xFF), unsigned((v >> 8) & 0xFF),
                     unsigned((v >> 16) & 0xFF), unsigned(v >> 24));
            hosts.push_back({ip, r->port});
          }
        }
        mdns_query_results_free(res);
      }
      // What discovery saw (for a USB log): when it changes, else once a minute.
      std::string seen;
      for (auto &h : hosts)
        seen += (seen.empty() ? "" : ", ") + h.host + ":" + std::to_string(h.port);
      if (seen != last_seen || millis() - said >= 60000) {
        said = millis();
        last_seen = seen;
        if (q != ESP_OK)
          ESP_LOGI(TAG, "mDNS lookup failed: %s", esp_err_to_name(q));
        else if (hosts.empty())
          ESP_LOGI(TAG, "mDNS: no other unit answered (%d answer%s)", answers, answers == 1 ? "" : "s");
        else
          ESP_LOGI(TAG, "mDNS: found %s", seen.c_str());
      }
      std::lock_guard<std::mutex> g(self->work_lock_);
      self->discovered_ = hosts;
    }
#else
    (void) looked;
#endif
  }
}
#endif

// ---------------------------------------------------------------- sockets

void PeerLink::listen_() {
  int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0)
    return;
  int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  struct sockaddr_in a {};
  a.sin_family = AF_INET;
  a.sin_port = htons(this->port_);
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(fd, reinterpret_cast<struct sockaddr *>(&a), sizeof(a)) != 0 || listen(fd, 2) != 0) {
    ESP_LOGW(TAG, "Can't listen on port %u (%d)", this->port_, errno);
    ::close(fd);
    return;
  }
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  this->listen_fd_ = fd;
}

void PeerLink::accept_() {
  struct sockaddr_in a {};
  socklen_t len = sizeof(a);
  int fd = accept(this->listen_fd_, reinterpret_cast<struct sockaddr *>(&a), &len);
  if (fd < 0)
    return;
  this->make_room_();
  if (this->conns_.size() >= MAX_CONNS) {
    ::close(fd);
    return;
  }
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  int one = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
  Conn c;
  c.fd = fd;
  char ip[INET_ADDRSTRLEN] = {0};
  if (inet_ntop(AF_INET, &a.sin_addr, ip, sizeof(ip)) != nullptr)
    c.ip = ip;
  c.stage = Stage::HELLO;
  c.since = c.last_rx = millis();
  this->conns_.push_back(std::move(c));
  this->send_hello_(this->conns_.back());
}

// At the limit, a connection that hasn't shown the pairing key (a stranger saying hello, or idling unpaired) gives
// way, oldest first, so idle connections can't keep the paired unit out; failing that, a request waiting for Allow.
// This unit's own pairing request and the paired link stay.
void PeerLink::make_room_() {
  if (this->conns_.size() < MAX_CONNS)
    return;
  Conn *old = nullptr;
  for (auto &c : this->conns_)
    if ((c.stage == Stage::CONNECTING || c.stage == Stage::HELLO || c.stage == Stage::OPEN || c.stage == Stage::AUTH) &&
        (old == nullptr || int32_t(c.since - old->since) < 0))
      old = &c;
  if (old == nullptr)  // then a request waiting on this unit (one at most): the paired unit still gets in
    for (auto &c : this->conns_)
      if (c.stage == Stage::PAIR_REVEAL || c.stage == Stage::PAIR_ANSWER)
        old = &c;
  if (old == nullptr)
    return;
  this->close_(*old, "making room");
  this->conns_.erase(std::remove_if(this->conns_.begin(), this->conns_.end(),
                                    [](const Conn &c) { return c.stage == Stage::CLOSED; }),
                     this->conns_.end());
}

void PeerLink::dial_(const std::string &ip, uint16_t port) {
  this->make_room_();
  if (this->conns_.size() >= MAX_CONNS)
    return;
  struct sockaddr_in a {};
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  if (inet_pton(AF_INET, ip.c_str(), &a.sin_addr) != 1)
    return;
  int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0)
    return;
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  int one = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
  if (connect(fd, reinterpret_cast<struct sockaddr *>(&a), sizeof(a)) != 0 && errno != EINPROGRESS) {
    ::close(fd);
    return;
  }
  Conn c;
  c.fd = fd;
  c.dialed = true;
  c.addr = ip + ":" + std::to_string(port);
  c.ip = ip;
  c.stage = Stage::CONNECTING;
  c.since = c.last_rx = millis();
  this->conns_.push_back(std::move(c));
}

void PeerLink::close_(Conn &c, const char *why) {
  if (c.fd >= 0) {
    if (!c.tx.empty() && c.stage != Stage::CONNECTING)
      ::send(c.fd, c.tx.data(), c.tx.size(), 0);  // a last word (an "unpaired" notice) goes out before closing
    c.tx.clear();
    ::close(c.fd);
    c.fd = -1;
  }
  const bool looked_here = c.dialed && !c.ip.empty() && (c.ip == this->addr_.typed || c.ip == this->addr_.last);
  if (c.stage == Stage::READY)
    ESP_LOGI(TAG, "Link to %s closed: %s", c.peer_name.c_str(), why);
  else if (looked_here && (c.stage == Stage::CONNECTING || c.stage == Stage::HELLO))
    ESP_LOGI(TAG, "Nothing at %s: %s", c.addr.c_str(), why);  // a typed or remembered address that didn't answer
  else
    ESP_LOGD(TAG, "Connection closed: %s", why);
  std::memset(c.eph_priv, 0, sizeof(c.eph_priv));
  c.pair_key.fill(0);
  c.stage = Stage::CLOSED;
}

void PeerLink::send_raw_(Conn &c, const std::vector<uint8_t> &body) {
  auto f = frame(body);
  if (c.tx.size() + f.size() > 64 * 1024) {
    this->close_(c, "the other unit isn't reading");
    return;
  }
  c.tx.insert(c.tx.end(), f.begin(), f.end());
  c.last_tx = millis();
}

void PeerLink::send_sealed_(Conn &c, const std::string &m) {
  if (!c.ch.started())
    return;
  this->send_raw_(c, c.ch.seal(m));
}

void PeerLink::hint_(uint8_t out[8]) const {
  std::memset(out, 0, 8);
  if (!this->paired())
    return;
  const char *t = "smoker-peer-hint";
  auto d = sha::hmac_sha256(this->paired_.key, 32, reinterpret_cast<const uint8_t *>(t), std::strlen(t));
  std::memcpy(out, d.data(), 8);
}

void PeerLink::send_hello_(Conn &c) {
  random_bytes(c.my_nonce.data(), c.my_nonce.size());
  std::vector<uint8_t> b;
  b.push_back('H');
  b.push_back(1);  // version
  for (int i = 0; i < 8; i++)
    b.push_back(uint8_t(this->id_ >> (8 * i)));
  b.insert(b.end(), c.my_nonce.begin(), c.my_nonce.end());
  uint8_t h[8];
  this->hint_(h);
  b.insert(b.end(), h, h + 8);
  b.push_back(uint8_t((this->prefer_ ? 1 : 0) | (this->paired() ? 2 : 0)));
  const std::string n = this->name_.substr(0, 31);
  b.insert(b.end(), n.begin(), n.end());
  this->send_raw_(c, b);
}

void PeerLink::heartbeat_(Conn &c) {
  std::string m(1, 'h');
  const bool link = this->grill_ != nullptr && this->grill_->has_own_link();
  const bool busy = this->busy_ && this->busy_();
  const bool range = this->grill_ != nullptr && this->grill_->grill_in_range();
  m.push_back(char((link ? 1 : 0) | (this->prefer_ ? 2 : 0) | (busy ? 4 : 0) | (range ? 8 : 0)));
  m += this->name_.substr(0, 31);
  this->send_sealed_(c, m);
}

// ---------------------------------------------------------------- the main loop

void PeerLink::loop() {
  const uint32_t now = millis();
  this->web_loop_(now);
  if (this->listen_fd_ < 0 && (this->listen_at_ == 0 || now - this->listen_at_ > 10000)) {
    this->listen_at_ = now;
    this->listen_();
  }
  if (this->listen_fd_ >= 0)
    this->accept_();

  // Addresses to try: the configured ones, the one typed on the page, the paired unit's last working one and what
  // mDNS found. Not one we're already talking to.
  std::vector<Host> hosts = this->static_hosts_;
  if (this->addr_.typed[0])
    hosts.push_back({this->addr_.typed, this->address_port_});
  if (this->addr_.last[0] && this->paired() && std::strcmp(this->addr_.last, this->addr_.typed) != 0)
    hosts.push_back({this->addr_.last, this->address_port_});
  {
    std::unique_lock<std::mutex> g(this->work_lock_, std::try_to_lock);
    if (g.owns_lock())
      hosts.insert(hosts.end(), this->discovered_.begin(), this->discovered_.end());
  }
  // While the paired unit is connected there's nobody else to talk to (pairing someone else starts from its page).
  if (this->peer_online())
    hosts.clear();
  for (auto it = this->dial_at_.begin(); it != this->dial_at_.end();)  // forget old tries: the list can't grow
    it = now - it->second >= DIAL_EVERY_MS ? this->dial_at_.erase(it) : std::next(it);
  for (auto &h : hosts) {
    const std::string key = h.host + ":" + std::to_string(h.port);
    bool have = false;
    for (auto &c : this->conns_)
      have = have || (c.addr == key && c.stage != Stage::CLOSED);
    if (have || this->dial_at_.count(key))
      continue;
    this->dial_at_[key] = now;
    this->dial_(h.host, h.port);
  }

  for (auto &c : this->conns_)
    this->service_(c);
  this->conns_.erase(std::remove_if(this->conns_.begin(), this->conns_.end(),
                                    [](const Conn &c) { return c.stage == Stage::CLOSED; }),
                     this->conns_.end());

  if (now - this->decided_at_ >= 500) {
    this->decided_at_ = now;
    this->decide_(now);
  }
  this->sync_loop_(now);
}

void PeerLink::service_(Conn &c) {
  const uint32_t now = millis();
  if (c.stage == Stage::CONNECTING) {
    int err = 0;
    socklen_t len = sizeof(err);
    // Writable means connected (or failed: SO_ERROR says which).
    fd_set w;
    FD_ZERO(&w);
    FD_SET(c.fd, &w);
    struct timeval tv {0, 0};
    const int rc = ::select(c.fd + 1, nullptr, &w, nullptr, &tv);
    if (rc < 0 || (rc == 0 && now - c.since > 5000)) {
      this->close_(c, "couldn't connect");
      return;
    }
    if (rc == 0)
      return;
    if (getsockopt(c.fd, SOL_SOCKET, SO_ERROR, &err, &len) != 0 || err != 0) {
      this->close_(c, "connection refused");
      return;
    }
    c.stage = Stage::HELLO;
    c.since = c.last_rx = now;
    this->send_hello_(c);
  }
  // write
  if (!c.tx.empty()) {
    ssize_t n = ::send(c.fd, c.tx.data(), c.tx.size(), 0);
    if (n > 0)
      c.tx.erase(c.tx.begin(), c.tx.begin() + n);
    else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
      this->close_(c, "send failed");
      return;
    }
  }
  // read (a bounded amount per loop)
  uint8_t buf[512];
  bool eof = false;
  for (int i = 0; i < 8; i++) {
    ssize_t n = ::recv(c.fd, buf, sizeof(buf), 0);
    if (n > 0) {
      c.last_rx = now;
      if (!c.rx.feed(buf, size_t(n))) {
        this->close_(c, "frame too long");
        return;
      }
      continue;
    }
    if (n == 0) {
      eof = true;  // read what came before the close first (an "unpaired" notice)
      break;
    }
    if (errno != EAGAIN && errno != EWOULDBLOCK) {
      this->close_(c, "receive failed");
      return;
    }
    break;
  }
  std::vector<uint8_t> body;
  while (c.stage != Stage::CLOSED && c.rx.next(body))
    this->handle_(c, body);
  if (eof && c.stage != Stage::CLOSED)
    this->close_(c, "closed by the other unit");
  if (c.stage == Stage::CLOSED)
    return;
  // timers
  if ((c.stage == Stage::HELLO || c.stage == Stage::AUTH) && now - c.since > HELLO_TIMEOUT_MS) {
    this->close_(c, c.stage == Stage::HELLO ? "no hello" : "it didn't show the pairing key");
    return;
  }
  if (c.stage == Stage::READY) {
    // Only frames sealed with the pairing key count: raw bytes from anyone else don't keep the link "online".
    if (int32_t(now - c.last_auth) > int32_t(OFFLINE_MS)) {  // (last_auth can be a moment after now)
      this->close_(c, "the other unit went quiet");
      return;
    }
    if (now - c.last_tx >= HEARTBEAT_MS)
      this->heartbeat_(c);
  } else if (c.stage != Stage::CONNECTING && c.stage != Stage::AUTH && c.stage != Stage::PAIR_ANSWER &&
             c.stage != Stage::PAIR_KEYED && c.stage != Stage::PAIR_REVEAL && now - c.last_rx > OPEN_IDLE_MS) {
    this->close_(c, "idle");
    return;
  } else if ((c.stage == Stage::OPEN || c.stage == Stage::PAIR_ANSWER || c.stage == Stage::PAIR_KEYED) &&
             now - c.last_tx > 5000) {
    this->send_raw_(c, {'p'});  // keep-alive while unpaired (no channel yet)
  }
}

void PeerLink::handle_(Conn &c, const std::vector<uint8_t> &b) {
  if (b.empty())
    return;
  const uint8_t t = b[0];
  if (t == 'p')
    return;  // keep-alive (unsealed: it counts for nothing once the channel is up)
  if (t == 'S') {
    std::string m;
    if (!c.ch.started() || !c.ch.open(b.data(), b.size(), m)) {
      this->close_(c, "a frame that didn't check out");
      return;
    }
    c.last_auth = millis();
    if (c.stage == Stage::AUTH)
      this->authed_(c);
    if (c.stage != Stage::CLOSED)
      this->handle_sealed_(c, m);
    return;
  }
  if (t == 'H') {
    if (c.stage != Stage::HELLO || b.size() < 1 + 1 + 8 + 16 + 8 + 1) {
      this->close_(c, "bad hello");
      return;
    }
    uint64_t id = 0;
    for (int i = 0; i < 8; i++)
      id |= uint64_t(b[2 + i]) << (8 * i);
    if (id == this->id_) {
      this->close_(c, "that's this unit");
      return;
    }
    c.peer_id = id;
    std::memcpy(c.peer_nonce.data(), b.data() + 10, 16);
    std::memcpy(c.peer_hint, b.data() + 26, 8);
    const bool peer_prefers = b[34] & 1;
    const bool peer_paired = b[34] & 2;
    c.peer_name.assign(reinterpret_cast<const char *>(b.data() + 35), std::min<size_t>(b.size() - 35, 31));
    for (auto &ch : c.peer_name)
      if (uint8_t(ch) < 0x20)
        ch = ' ';
    if (c.peer_name.empty())
      c.peer_name = "Smoker";
    // The id in a hello is only a claim: nothing is closed for it here. Two connections to the paired unit are sorted
    // out once each has shown the pairing key (authed_); an unpaired duplicate (both dialled) gives way to the one
    // the lower id dialled.
    uint8_t mine[8];
    this->hint_(mine);
    const bool ours = this->paired() && this->paired_.peer_id == id && same(mine, c.peer_hint, 8);
    if (!ours) {
      for (auto &o : this->conns_) {
        if (&o == &c || o.peer_id != id || o.stage != Stage::OPEN)
          continue;
        const uint64_t dialer_o = o.dialed ? this->id_ : id, dialer_c = c.dialed ? this->id_ : id;
        const uint64_t keep = std::min(this->id_, id);
        if (dialer_c == keep && dialer_o != keep)
          this->close_(o, "duplicate");
        else {
          this->close_(c, "duplicate");
          return;
        }
      }
    }
    if (ours) {
      // It says it has the pairing key: prove it (READY on the first sealed frame that checks out).
      Key k;
      std::memcpy(k.data(), this->paired_.key, 32);
      c.ch.start(k, this->id_, c.my_nonce, id, c.peer_nonce);
      c.stage = Stage::AUTH;
      c.since = millis();
      c.last_tx = 0;
      this->heartbeat_(c);
    } else {
      c.stage = Stage::OPEN;
      c.peer_prefers = peer_prefers;
      c.peer_paired_other = peer_paired;
      if (this->paired() && this->paired_.peer_id == id)
        ESP_LOGW(TAG, "%s no longer has this unit's pairing: pair them again", c.peer_name.c_str());
      else
        ESP_LOGI(TAG, "Found %s on the network (not paired with this unit)", c.peer_name.c_str());
    }
    this->update_status_();
    return;
  }
  if (t == 'A') {  // the other unit asks to pair: a commitment to its key (the key itself comes in 'R')
    if (c.stage != Stage::OPEN || b.size() != 33)
      return;
    auto not_taken = [&](const std::string &why) {
      std::vector<uint8_t> r{'N'};
      r.insert(r.end(), why.begin(), why.end());
      this->send_raw_(c, r);
    };
    // The paired unit is connected and has shown the key: a request in its name on another connection is someone else.
    for (auto &o : this->conns_)
      if (&o != &c && o.stage == Stage::READY && o.peer_id == c.peer_id) {
        this->close_(c, "the paired unit is already connected");
        return;
      }
    // Two requests claiming the same unit: there's no telling which is real, so neither stays. Checked first, so a
    // second request in the waiting one's name is always refused with it, however soon it comes.
    for (auto &o : this->conns_) {
      if (&o == &c || o.stage != Stage::PAIR_ANSWER || o.peer_id != c.peer_id)
        continue;
      this->send_sealed_(o, "ntwo requests came in this unit's name: ask again");
      this->close_(o, "two pairing requests in one name");
      this->close_(c, "two pairing requests in one name");
      this->pair_result_ = "Two pairing requests said they were " + c.peer_name +
                           ": both refused. Ask again from " + c.peer_name + ".";
      ESP_LOGW(TAG, "%s", this->pair_result_.c_str());
      this->set_status_(this->pair_result_);
      return;
    }
    // A key exchange costs time: one request every few seconds, checked before a waiting request is touched (so a
    // stream of requests can't keep breaking a real one).
    const uint32_t now = millis();
    if (this->pair_attempt_at_ != 0 && now - this->pair_attempt_at_ < PAIR_EVERY_MS) {
      not_taken("busy: try again in a few seconds");
      return;
    }
    // One request waits at a time.
    for (auto &o : this->conns_) {
      if (&o == &c || (o.stage != Stage::PAIR_REVEAL && o.stage != Stage::PAIR_ANSWER))
        continue;
      if (o.stage == Stage::PAIR_REVEAL) {
        // A request that hasn't shown its key (a real unit sends it at once after 'B', and this one is at least
        // PAIR_EVERY_MS old) doesn't hold the place.
        std::memset(o.eph_priv, 0, 32);
        this->close_(o, "pairing request not finished");
        continue;
      }
      not_taken("another pairing request is waiting there");
      return;
    }
    this->pair_attempt_at_ = now ? now : 1;
    std::memcpy(c.commit.data(), b.data() + 1, 32);
    random_bytes(c.eph_priv, 32);
    x25519_base(c.eph_pub, c.eph_priv);
    std::vector<uint8_t> r{'B'};
    r.insert(r.end(), c.eph_pub, c.eph_pub + 32);
    this->send_raw_(c, r);
    c.stage = Stage::PAIR_REVEAL;
    c.since = now;
    return;
  }
  if (t == 'R') {  // the asking unit's key, which must match what it committed to
    if (c.stage != Stage::PAIR_REVEAL || b.size() != 33)
      return;
    if (!(pairing_commit(b.data() + 1) == c.commit)) {
      std::memset(c.eph_priv, 0, 32);
      this->close_(c, "the pairing key didn't match its commitment");
      return;
    }
    uint8_t shared[32];
    x25519(shared, c.eph_priv, b.data() + 1);
    const Key k = pairing_key(shared, this->id_, c.eph_pub, c.peer_id, b.data() + 1);
    std::memset(shared, 0, 32);
    std::memset(c.eph_priv, 0, 32);
    c.pair_key = k;
    c.code = pairing_code(k);
    c.ch.start(k, this->id_, c.my_nonce, c.peer_id, c.peer_nonce);
    c.stage = Stage::PAIR_ANSWER;
    c.since = millis();
    if (++this->req_seq_ == 0)
      ++this->req_seq_;
    c.req = this->req_seq_;
    ESP_LOGI(TAG, "Pairing request from %s · code %06u: allow it on this unit's page", c.peer_name.c_str(),
             unsigned(c.code));
    this->set_status_("Pairing request from " + c.peer_name + " · code " + six(c.code) +
                      " · allow it on this unit's page");
    return;
  }
  if (t == 'N') {  // the other unit didn't take our request (busy, or another one is waiting there)
    if (c.stage != Stage::PAIR_SENT)
      return;
    std::string why(reinterpret_cast<const char *>(b.data() + 1), std::min<size_t>(b.size() - 1, 60));
    for (auto &ch : why)
      if (uint8_t(ch) < 0x20 || uint8_t(ch) > 0x7e)
        ch = ' ';
    std::memset(c.eph_priv, 0, 32);
    c.stage = Stage::OPEN;
    c.since = millis();
    this->pair_result_ = "Couldn't pair with " + c.peer_name + ": " + why;
    ESP_LOGW(TAG, "%s", this->pair_result_.c_str());
    this->set_status_(this->pair_result_);
    return;
  }
  if (t == 'B') {  // our request answered: key exchanged; the other unit waits for Allow
    if (c.stage != Stage::PAIR_SENT || b.size() != 33)
      return;
    uint8_t shared[32];
    x25519(shared, c.eph_priv, b.data() + 1);
    const Key k = pairing_key(shared, this->id_, c.eph_pub, c.peer_id, b.data() + 1);
    std::memset(shared, 0, 32);
    std::memset(c.eph_priv, 0, 32);
    c.pair_key = k;
    c.code = pairing_code(k);
    c.ch.start(k, this->id_, c.my_nonce, c.peer_id, c.peer_nonce);
    std::vector<uint8_t> r{'R'};  // now our key, which the commitment already fixed
    r.insert(r.end(), c.eph_pub, c.eph_pub + 32);
    this->send_raw_(c, r);
    c.stage = Stage::PAIR_KEYED;
    c.since = millis();
    ESP_LOGI(TAG, "Pairing with %s · code %06u: allow it there", c.peer_name.c_str(), unsigned(c.code));
    this->set_status_("Pairing with " + c.peer_name + " · code " + six(c.code) +
                      " · check " + c.peer_name + " shows the same code and tap Allow there");
    return;
  }
  this->close_(c, "unexpected frame");
}

void PeerLink::handle_sealed_(Conn &c, const std::string &m) {
  if (m.empty())
    return;
  const char t = m[0];
  if (c.stage == Stage::PAIR_KEYED && (t == 'k' || t == 'n')) {
    if (t == 'n') {
      c.ch.stop();
      c.pair_key.fill(0);
      c.stage = Stage::OPEN;
      this->pair_result_ = "Couldn't pair with " + c.peer_name + ": " + m.substr(1, 60);
      ESP_LOGW(TAG, "%s", this->pair_result_.c_str());
      this->set_status_(this->pair_result_);
      return;
    }
    // Paired. The channel already runs on the pairing key and this connection's nonces: carry on with it.
    c.stage = Stage::READY;
    c.last_auth = millis();
    this->sync_joined_();  // this unit joins the other: its cook and settings are taken over (peer_sync.cpp)
    this->save_paired_(c.peer_id, c.pair_key, c.peer_name);
    this->remember_address_(c);
    this->pair_result_ = "Paired with " + c.peer_name;
    this->heartbeat_(c);
    this->authed_(c);
    return;
  }
  if (c.stage != Stage::READY)
    return;
  switch (t) {
    case 'h':
      if (m.size() >= 2) {
        const uint8_t f = uint8_t(m[1]);
        c.peer_has_link = f & 1;
        c.peer_prefers = f & 2;
        c.peer_busy = f & 4;
        c.peer_in_range = f & 8;
        std::string n = m.substr(2, 31);
        if (!n.empty() && n != c.peer_name) {
          c.peer_name = n;
          if (n != this->paired_.peer_name) {
            std::strncpy(this->paired_.peer_name, n.c_str(), sizeof(this->paired_.peer_name) - 1);
            this->pref_.save(&this->paired_);
          }
        }
      }
      return;
    case 's':
      if (this->grill_ != nullptr && !this->grill_->has_own_link())
        this->grill_->on_peer_status(reinterpret_cast<const uint8_t *>(m.data() + 1), m.size() - 1);
      return;
    case 'c':
      if (m.size() == 6 && this->grill_ != nullptr) {
        const uint8_t kind = uint8_t(m[1]);
        const uint16_t a = uint16_t(uint8_t(m[2]) | uint8_t(m[3]) << 8), b = uint16_t(uint8_t(m[4]) | uint8_t(m[5]) << 8);
        const std::string why = this->grill_->peer_command(kind, a, b);
        if (!why.empty()) {
          ESP_LOGW(TAG, "A command from %s wasn't sent: %s", c.peer_name.c_str(), why.c_str());
          // Tell it why, so its screen and page say so (an older unit ignores the answer).
          std::string ans(1, 'a');
          ans.push_back(char(kind));
          ans.push_back(char(a & 0xFF));
          ans.push_back(char(a >> 8));
          ans += (this->name_ + ": " + why).substr(0, 120);
          this->send_sealed_(c, ans);
        }
      }
      return;
    case 'a':
      if (m.size() > 4 && m.size() <= 4 + 120 && this->grill_ != nullptr && !this->grill_->has_own_link()) {
        std::string why = m.substr(4);
        for (char &ch : why)
          if (uint8_t(ch) < 0x20 || ch == 0x7F)
            ch = ' ';
        this->grill_->on_peer_answer(uint8_t(m[1]), uint16_t(uint8_t(m[2]) | uint8_t(m[3]) << 8), why);
      }
      return;
    case 'r':
      c.peer_has_link = false;
      this->neither_since_ = millis();
      return;
    case 'x':
      ESP_LOGI(TAG, "%s forgot the pairing", c.peer_name.c_str());
      this->paired_ = Paired{};
      this->pref_.save(&this->paired_);
      this->close_(c, "unpaired");
      this->update_status_();
      return;
    default: {
      auto it = this->handlers_.find(t);
      if (it != this->handlers_.end())
        it->second(m.substr(1));
      return;
    }
  }
}

std::vector<Request> PeerLink::requests() const {
  std::vector<Request> out;
  for (auto &c : this->conns_)
    if (c.stage == Stage::PAIR_ANSWER)
      out.push_back({c.peer_id, c.peer_name, c.code, c.req, this->paired()});
  return out;
}

std::string PeerLink::answer(uint64_t id, uint32_t req, bool allow) {
  Conn *c = nullptr;
  for (auto &o : this->conns_)
    if (o.peer_id == id && o.req == req && req != 0 && o.stage == Stage::PAIR_ANSWER)
      c = &o;
  if (c == nullptr)
    return "that request has gone: ask again from the other unit";
  if (!allow) {
    this->send_sealed_(*c, "nrefused on this unit");
    c->ch.stop();
    c->pair_key.fill(0);
    c->stage = Stage::OPEN;
    c->req = 0;
    ESP_LOGI(TAG, "Pairing with %s refused", c->peer_name.c_str());
    this->update_status_();
    return "";
  }
  // Allowed: the channel already runs on the pairing key.
  this->send_sealed_(*c, "k");
  c->stage = Stage::READY;
  c->req = 0;
  c->last_auth = millis();
  this->save_paired_(id, c->pair_key, c->peer_name);
  this->remember_address_(*c);
  this->pair_result_ = "Paired with " + c->peer_name;
  this->heartbeat_(*c);
  this->authed_(*c);
  return "";
}

// A connection has shown the pairing key. Two of them to the paired unit (both dialled): keep the one the lower id
// dialled, once both have shown it; one still proving itself is left to finish or time out.
void PeerLink::authed_(Conn &c) {
  if (c.stage == Stage::AUTH) {
    c.stage = Stage::READY;
    ESP_LOGI(TAG, "Connected to %s", c.peer_name.c_str());
    this->remember_address_(c);
  }
  for (auto &o : this->conns_) {
    if (&o == &c || o.peer_id != c.peer_id || o.stage == Stage::CLOSED)
      continue;
    if (o.stage == Stage::OPEN || o.stage == Stage::HELLO || o.stage == Stage::PAIR_REVEAL ||
        o.stage == Stage::PAIR_ANSWER) {
      this->close_(o, "duplicate");  // a claim in its name that never showed the key
      continue;
    }
    if (o.stage != Stage::READY)
      continue;
    const uint64_t dialer_o = o.dialed ? this->id_ : c.peer_id, dialer_c = c.dialed ? this->id_ : c.peer_id;
    const uint64_t keep = std::min(this->id_, c.peer_id);
    // Both dialled by the same unit: the newer one (the older is likely left over from before it restarted).
    if (dialer_o == dialer_c || (dialer_c == keep && dialer_o != keep))
      this->close_(o, "duplicate");
    else {
      this->close_(c, "duplicate");
      return;
    }
  }
  this->update_status_();
}

// Where an address may point: a home network (the rule mDNS results follow). The host build (tests) runs both units
// on one machine, so it takes loopback too; a board has none to reach.
static bool address_ok(const std::string &a) {
  if (typed_home_v4(a))
    return true;
#ifndef USE_ESP32
  unsigned v[4];
  return parse_v4(a, v) && v[0] == 127;
#else
  return false;
#endif
}

// The paired unit answered here: try this address first next time it's away (mDNS may not find it again).
void PeerLink::remember_address_(Conn &c) {
  if (c.ip.empty() || c.ip.size() >= sizeof(this->addr_.last) || !address_ok(c.ip) || c.ip == this->addr_.last)
    return;
  std::strncpy(this->addr_.last, c.ip.c_str(), sizeof(this->addr_.last) - 1);
  this->addr_pref_.save(&this->addr_);
  ESP_LOGI(TAG, "%s is at %s", c.peer_name.c_str(), c.ip.c_str());
}

std::string PeerLink::set_typed_address(const std::string &a) {
  if (!a.empty() && !address_ok(a))
    return "type the other unit's IPv4 address on your home network, like 192.168.1.20";
  if (a == this->addr_.typed)
    return "";
  std::memset(this->addr_.typed, 0, sizeof(this->addr_.typed));
  std::strncpy(this->addr_.typed, a.c_str(), sizeof(this->addr_.typed) - 1);
  this->addr_pref_.save(&this->addr_);
  this->dial_at_.erase(a + ":" + std::to_string(this->address_port_));  // look now, not in 10 s
  if (a.empty())
    ESP_LOGI(TAG, "No typed address: looking with mDNS only");
  else
    ESP_LOGI(TAG, "Looking for the other unit at %s", a.c_str());
  this->update_status_();
  return "";
}

void PeerLink::save_paired_(uint64_t id, const Key &k, const std::string &name) {
  // A new pairing replaces the old one: tell the old unit, if it's here, and drop it.
  for (auto &o : this->conns_)
    if (o.stage == Stage::READY && o.peer_id != id && o.peer_id == this->paired_.peer_id) {
      this->send_sealed_(o, "x");
      this->close_(o, "paired with another unit");
    }
  Paired p{};
  p.peer_id = id;
  std::memcpy(p.key, k.data(), 32);
  std::strncpy(p.peer_name, name.c_str(), sizeof(p.peer_name) - 1);
  this->paired_ = p;
  this->pref_.save(&this->paired_);
  ESP_LOGI(TAG, "Paired with %s", name.c_str());
  this->update_status_();
}

PeerLink::Conn *PeerLink::ready_() {
  for (auto &c : this->conns_)
    if (c.stage == Stage::READY)
      return &c;
  return nullptr;
}

bool PeerLink::peer_online() const {
  for (auto &c : this->conns_)
    if (c.stage == Stage::READY && millis() - c.last_auth < OFFLINE_MS)
      return true;
  return false;
}

bool PeerLink::i_lead_ties_() const {
  for (auto &c : this->conns_)
    if (c.stage == Stage::READY)
      return this->prefer_ != c.peer_prefers ? this->prefer_ : this->id_ < c.peer_id;
  return true;
}

bool PeerLink::companion_() const { return this->grill_ != nullptr && this->grill_->companion(); }

bool PeerLink::passive() const {
  // A companion is never in charge once paired: the controller it works through is, even while it can't be reached
  // (then nobody here sends anything to the grill or to phones).
  if (this->companion_())
    return this->paired();
  if (!this->peer_online())
    return false;
  if (this->grill_ != nullptr && this->grill_->has_own_link())
    return false;
  for (auto &c : this->conns_)
    if (c.stage == Stage::READY && c.peer_has_link)
      return true;
  return !this->i_lead_ties_();  // neither holds the grill: the relay (or the lower id) is in charge
}

bool PeerLink::following() const {
  return this->grill_ != nullptr && this->grill_->active_transport() == gravity980::Gravity980Component::Transport::PEER;
}

std::vector<Found> PeerLink::found() const {
  std::vector<Found> out;
  for (auto &c : this->conns_)
    if (c.stage == Stage::OPEN || c.stage == Stage::PAIR_SENT || c.stage == Stage::PAIR_KEYED ||
        c.stage == Stage::PAIR_REVEAL || c.stage == Stage::PAIR_ANSWER)
      out.push_back({c.peer_id, c.peer_name, c.peer_paired_other});
  return out;
}

std::string PeerLink::pair(uint64_t id) {
  Conn *c = nullptr;
  for (auto &o : this->conns_)
    if (o.peer_id == id && o.stage == Stage::OPEN)
      c = &o;
  if (c == nullptr)
    return "that unit isn't on the network right now";
  random_bytes(c->eph_priv, 32);
  x25519_base(c->eph_pub, c->eph_priv);
  std::vector<uint8_t> b{'A'};  // the commitment first; the key itself goes once the other unit has sent its own
  const Key commit = pairing_commit(c->eph_pub);
  b.insert(b.end(), commit.begin(), commit.end());
  this->send_raw_(*c, b);
  c->stage = Stage::PAIR_SENT;
  c->since = millis();
  this->pair_result_.clear();
  this->set_status_("Pairing with " + c->peer_name + "…");
  return "";
}

void PeerLink::forget() {
  for (auto &c : this->conns_)
    if (c.stage == Stage::READY) {
      this->send_sealed_(c, "x");
      this->close_(c, "unpaired");
    }
  this->paired_ = Paired{};
  this->pref_.save(&this->paired_);
  if (this->addr_.last[0]) {  // where the forgotten unit was (a typed address stays: it's this page's setting)
    std::memset(this->addr_.last, 0, sizeof(this->addr_.last));
    this->addr_pref_.save(&this->addr_);
  }
  this->pair_result_.clear();
  if (this->grill_ != nullptr)
    this->grill_->set_held_off(false);
  ESP_LOGI(TAG, "Pairing forgotten");
  this->update_status_();
}

size_t PeerLink::tx_backlog_() {
  Conn *c = this->ready_();
  return c == nullptr ? SIZE_MAX : c->tx.size();
}

bool PeerLink::send(char type, const std::string &payload) {
  Conn *c = this->ready_();
  if (c == nullptr)
    return false;
  this->send_sealed_(*c, std::string(1, type) + payload);
  return true;
}

// ---------------------------------------------------------------- who holds the grill

void PeerLink::decide_(uint32_t now) {
  // A pairing request that got no answer, or no Allow in time: the asking side closes (a fresh connection starts
  // clean); the asked side refuses it.
  for (auto &c : this->conns_) {
    if ((c.stage == Stage::PAIR_SENT && now - c.since > 20000) ||
        (c.stage == Stage::PAIR_KEYED && now - c.since > ALLOW_MS + 10000)) {
      this->pair_result_ = c.peer_name + (c.stage == Stage::PAIR_SENT ? " didn't answer the pairing"
                                                                      : " didn't allow the pairing in time");
      this->close_(c, "pairing not answered");
      this->set_status_(this->pair_result_);
    } else if (c.stage == Stage::PAIR_REVEAL && now - c.since > 5000) {  // the key follows 'B' at once
      std::memset(c.eph_priv, 0, 32);
      this->close_(c, "pairing request not finished");
    } else if (c.stage == Stage::PAIR_ANSWER && now - c.since > ALLOW_MS) {
      this->send_sealed_(c, "nnot allowed in time");
      c.ch.stop();
      c.pair_key.fill(0);
      c.stage = Stage::OPEN;
      c.req = 0;
      ESP_LOGI(TAG, "Pairing request from %s expired", c.peer_name.c_str());
    }
  }
  Conn *c = this->ready_();
  const bool online = this->peer_online();
  if (online && !this->was_online_) {
    this->peer_up_since_ = now;
    this->sync_connected_();
    for (auto &cb : this->connected_cbs_)
      cb();
  }
  this->was_online_ = online;
  if (this->grill_ == nullptr) {
    this->update_status_();
    return;
  }
  LinkInputs in;
  in.i_have_link = this->grill_->has_own_link();
  in.peer_online = online && c != nullptr;
  in.peer_has_link = in.peer_online && c->peer_has_link;
  in.i_prefer = this->prefer_;
  in.peer_prefers = in.peer_online && c->peer_prefers;
  in.i_win_tie = in.peer_online && this->id_ < c->peer_id;
  in.peer_up_ms = in.peer_online ? now - this->peer_up_since_ : 0;
  if (in.peer_online && !in.i_have_link && !in.peer_has_link) {
    if (this->neither_since_ == 0)
      this->neither_since_ = now ? now : 1;
    in.neither_ms = now - this->neither_since_;
  } else {
    this->neither_since_ = 0;
  }
  in.released_ms = this->released_ ? now - this->released_at_ : UINT32_MAX;
  if (this->released_ && in.released_ms > 20 * 60000)
    this->released_ = false;  // long enough ago to forget (millis() wraps)
  in.cook_busy = this->busy_ && this->busy_();
  in.i_companion = this->companion_();
  const std::string who = c != nullptr ? c->peer_name : this->paired_.peer_name;
  if (in.i_companion) {
    // What the companion's grill status says while it isn't reading the grill through the controller.
    this->grill_->set_hold_note(
        !this->paired()      ? std::string("Not paired: the Smoker Companion reads the grill through the garage controller (pair with it)")
        : !in.peer_online    ? "Can't reach " + who + ": no grill readings until it's back"
        : !in.peer_has_link  ? who + " isn't connected to the grill"
                             : std::string());
  }
  switch (link_action(in)) {
    case LinkAction::CONNECT:
      this->grill_->set_held_off(false);
      break;
    case LinkAction::HOLD_OFF:
      this->grill_->set_held_off(true, who);
      break;
    case LinkAction::RELEASE:
      ESP_LOGI(TAG, "Handing the grill to %s", who.c_str());
      this->send_sealed_(*c, "r");
      this->released_ = true;
      this->released_at_ = now;
      this->grill_->set_held_off(true, who);
      break;
  }
  this->update_status_();
}

void PeerLink::set_status_(const std::string &s) {
  if (s == this->status_)
    return;
  this->status_ = s;
#ifdef USE_TEXT_SENSOR
  if (this->status_ts_ != nullptr)
    this->status_ts_->publish_state(s);
#endif
}

void PeerLink::update_status_() {
  for (auto &c : this->conns_)
    if (c.stage == Stage::PAIR_SENT || c.stage == Stage::PAIR_KEYED || c.stage == Stage::PAIR_ANSWER)
      return;  // "Pairing with …" stays until it's done
  const bool comp = this->companion_();
  if (!this->paired()) {
    auto f = this->found();
    if (!f.empty()) {
      this->set_status_(comp ? "Not paired · " + f[0].name + " found: pair with it to read the grill"
                             : "Not paired · " + f[0].name + " found on the network");
      return;
    }
    // Nothing found: mDNS may not get through this network. Say what to do about it.
    const std::string other = comp ? "garage controller" : "other unit";
    if (this->addr_.typed[0])
      this->set_status_("Not paired · nothing answers at " + std::string(this->addr_.typed) + ": check the " + other +
                        " is on and its address (on its screen or your router)");
    else
      this->set_status_("Not paired · no " + other + " found. If it's on, type its address on this unit's page under "
                        "Setup › Second unit");
    return;
  }
  const std::string n = this->paired_.peer_name;
  if (!this->peer_online()) {
    this->set_status_(comp ? "Works through " + n + " · not reachable: no grill readings"
                           : "Paired with " + n + " · not reachable: this unit runs on its own");
    return;
  }
  Conn *c = this->ready_();
  if (comp) {
    this->set_status_("Works through " + n + " · connected · " +
                      (c != nullptr && c->peer_has_link ? std::string("it holds the grill")
                                                        : std::string("it isn't connected to the grill")));
    return;
  }
  const bool mine = this->grill_ != nullptr && this->grill_->has_own_link();
  this->set_status_("Paired with " + n + " · connected · " +
                    (mine ? std::string("this unit holds the grill")
                     : c != nullptr && c->peer_has_link ? "it holds the grill"
                                                        : std::string("neither is connected to the grill")));
}

}  // namespace peer
}  // namespace esphome
