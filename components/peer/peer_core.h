#pragma once
// The link between two smoker units (a garage relay and a screen box, or any two): the parts that need no hardware,
// so the host tests cover them (tests/test_core.cpp).
//
//  - Pairing (Pair on one unit, Allow on the other): an X25519 key exchange over the home network. The asking unit
//    commits to its key first (pairing_commit) and shows it only after the other has sent its own, so nobody in
//    between can try keys until the codes match. Both show a six-digit code from the exchanged key (pairing_code),
//    and the unit asked waits for a person to tap Allow on it.
//    Both keep a 32-byte pairing key; nothing else is stored.
//  - Every later connection: each side sends a fresh 16-byte nonce; per-direction keys come from the pairing key and
//    both nonces, and every frame is ChaCha20-encrypted and HMAC-SHA256-tagged with a counter that must rise, so a
//    recorded frame can't be replayed, in this connection or another. A unit without the key can't read or send.
//  - Who holds the grill's one Bluetooth connection (link_action): the unit that has it keeps it; a unit whose peer
//    is online and holding it stays off; the preferred unit (the relay) gets it back when both are up.
// What crosses the link is data (cook state, readings, edits), never code.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace esphome {
namespace peer {

using Key = std::array<uint8_t, 32>;
/// An IPv4 address on a home network (private or link-local), from its first two octets: the only kind mDNS can make
/// this unit call.
inline bool home_v4(unsigned a, unsigned b) {
  return a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) || (a == 169 && b == 254);
}
/// A typed IPv4 address ("192.168.1.20", four plain decimal parts 0-255, nothing else): its four parts, or false.
inline bool parse_v4(const std::string &s, unsigned out[4]) {
  if (s.empty() || s.size() > 15)
    return false;
  unsigned part = 0, n = 0, digits = 0;
  for (size_t i = 0; i <= s.size(); i++) {
    const char ch = i < s.size() ? s[i] : '.';
    if (ch >= '0' && ch <= '9') {
      if (++digits > 3)
        return false;
      part = part * 10 + unsigned(ch - '0');
      continue;
    }
    if (ch != '.' || digits == 0 || part > 255 || n >= 4)
      return false;
    out[n++] = part;
    part = digits = 0;
  }
  return n == 4;
}
/// A typed address the page may ask this unit to look at: a home-network IPv4 address (the same rule as mDNS's).
inline bool typed_home_v4(const std::string &s) {
  unsigned v[4];
  return parse_v4(s, v) && home_v4(v[0], v[1]);
}
using Nonce = std::array<uint8_t, 16>;

// ---- primitives ----
/// X25519 (RFC 7748): out = scalar * point (32-byte little-endian u-coordinates).
void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);
/// The public key for a private one (scalar * 9).
void x25519_base(uint8_t out[32], const uint8_t scalar[32]);
/// ChaCha20 (RFC 8439): XOR data in place with the key stream from (key, nonce, counter).
void chacha20_xor(const uint8_t key[32], const uint8_t nonce[12], uint32_t counter, uint8_t *data, size_t len);
/// a and b equal, in time that doesn't depend on where they differ.
bool same(const uint8_t *a, const uint8_t *b, size_t len);

// ---- pairing ----
/// The pairing key both units derive from the exchange (ids and public keys sorted, so both get the same key).
Key pairing_key(const uint8_t shared[32], uint64_t id_a, const uint8_t pub_a[32], uint64_t id_b,
                const uint8_t pub_b[32]);
/// What the asking unit sends before its public key: a hash that binds it to that key.
Key pairing_commit(const uint8_t pub[32]);
/// A six-digit number both units can show while pairing (the same on both only if nobody sat in between).
uint32_t pairing_code(const Key &k);

// ---- sealed frames ----
class Channel {
 public:
  static constexpr size_t TAG = 16;
  static constexpr size_t OVERHEAD = 1 + 8 + TAG;  // type, counter, tag
  /// Start a connection: the pairing key, both units' ids and both nonces (each side's own first).
  void start(const Key &k, uint64_t my_id, const Nonce &my_nonce, uint64_t peer_id, const Nonce &peer_nonce);
  bool started() const { return this->started_; }
  void stop() { *this = Channel(); }
  /// A frame body ('S', counter, ciphertext, tag) for this plaintext.
  std::vector<uint8_t> seal(const uint8_t *data, size_t len);
  std::vector<uint8_t> seal(const std::string &s) { return this->seal(reinterpret_cast<const uint8_t *>(s.data()), s.size()); }
  /// Check and decrypt a frame body from the peer. False (and out untouched) for a bad tag, an old counter or junk.
  bool open(const uint8_t *body, size_t len, std::string &out);

 protected:
  bool started_{false};
  Key send_enc_{}, send_mac_{}, recv_enc_{}, recv_mac_{};
  uint64_t send_ctr_{0};
  uint64_t recv_next_{0};  // the lowest counter still accepted
};

// ---- the byte stream: [u16 length][body] ----
class FrameReader {
 public:
  static constexpr size_t MAX_FRAME = 16384;
  /// Append received bytes. False if a frame is too long (the connection should be dropped).
  bool feed(const uint8_t *data, size_t len);
  /// The next complete frame body, if one is there.
  bool next(std::vector<uint8_t> &body);
  void clear() { this->buf_.clear(); }

 protected:
  std::vector<uint8_t> buf_;
};
/// [u16 length][body] for writing.
std::vector<uint8_t> frame(const std::vector<uint8_t> &body);

// ---- who holds the grill link ----
enum class LinkAction : uint8_t {
  CONNECT,   // this unit may hold (or keep) the grill's Bluetooth connection
  HOLD_OFF,  // stay off: the peer has it, or is about to get it
  RELEASE,   // let go now, so the peer (the preferred unit) can take it
};
struct LinkInputs {
  bool i_have_link{false};    // connected to the grill right now
  bool peer_online{false};    // heard from the peer within the last few seconds
  bool peer_has_link{false};  // the peer says it's connected to the grill
  bool i_prefer{false};       // this unit is the one that should hold the link (the relay)
  bool peer_prefers{false};
  bool i_win_tie{false};      // when neither or both prefer: the lower unit id
  uint32_t neither_ms{0};     // both online and neither connected for this long
  uint32_t peer_up_ms{0};     // the peer has been online without a break for this long
  uint32_t released_ms{UINT32_MAX};  // since this unit last let go for the peer (UINT32_MAX = never)
  bool cook_busy{false};      // a program step is changing the pit right now: don't hand over mid-change
  bool i_companion{false};    // this unit never holds the link (the companion box): it always reads through the peer
};
static constexpr uint32_t PEER_GRACE_MS = 30000;      // the other unit's turn to connect before this one tries
static constexpr uint32_t HANDBACK_AFTER_MS = 60000;  // the preferred unit online this long before it gets the link
static constexpr uint32_t RELEASE_HOLD_MS = 45000;    // after letting go: the peer's window to connect
LinkAction link_action(const LinkInputs &in);

/// Keeping the two units' records the same (peer_sync.cpp): whether to take one the other unit sent.
///  - A change made there just now: always.
///  - On meeting again (snapshot): a cook (journal entry or replay) this unit never heard of: yes, unless empty;
///    anything else: the newer change; changed at the same time (or neither changed it since): the unit in charge's.
struct RecordInputs {
  bool snapshot{false};
  bool journal{false};       // a cook or its replay
  bool known_here{false};    // this unit has (or had) it
  uint32_t local_epoch{0};
  uint32_t remote_epoch{0};
  bool remote_empty{false};  // deleted there
  bool this_follows{false};  // this unit follows the other (it doesn't hold the grill)
};
bool take_record(const RecordInputs &in);

}  // namespace peer
}  // namespace esphome
