#include "peer_core.h"

#include <cstring>

#include "sha256.h"

namespace esphome {
namespace peer {

// ---------------------------------------------------------------- X25519 (after TweetNaCl, public domain)
namespace {
using gf = int64_t[16];
const gf K121665 = {0xDB41, 1};

void car(int64_t *o) {
  for (int i = 0; i < 16; i++) {
    o[i] += (int64_t(1) << 16);
    const int64_t c = o[i] >> 16;  // arithmetic shift (every compiler we build with)
    o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
    o[i] -= c * 65536;
  }
}
void sel(int64_t *p, int64_t *q, int b) {
  const int64_t c = ~(int64_t(b) - 1);
  for (int i = 0; i < 16; i++) {
    const int64_t t = c & (p[i] ^ q[i]);
    p[i] ^= t;
    q[i] ^= t;
  }
}
void pack(uint8_t *o, const int64_t *n) {
  int64_t m[16], t[16];
  for (int i = 0; i < 16; i++)
    t[i] = n[i];
  car(t);
  car(t);
  car(t);
  for (int j = 0; j < 2; j++) {
    m[0] = t[0] - 0xffed;
    for (int i = 1; i < 15; i++) {
      m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
      m[i - 1] &= 0xffff;
    }
    m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
    const int b = int((m[15] >> 16) & 1);
    m[14] &= 0xffff;
    sel(t, m, 1 - b);
  }
  for (int i = 0; i < 16; i++) {
    o[2 * i] = uint8_t(t[i] & 0xff);
    o[2 * i + 1] = uint8_t((t[i] >> 8) & 0xff);
  }
}
void unpack(int64_t *o, const uint8_t *n) {
  for (int i = 0; i < 16; i++)
    o[i] = n[2 * i] + (int64_t(n[2 * i + 1]) << 8);
  o[15] &= 0x7fff;
}
void add(int64_t *o, const int64_t *a, const int64_t *b) {
  for (int i = 0; i < 16; i++)
    o[i] = a[i] + b[i];
}
void sub(int64_t *o, const int64_t *a, const int64_t *b) {
  for (int i = 0; i < 16; i++)
    o[i] = a[i] - b[i];
}
void mul(int64_t *o, const int64_t *a, const int64_t *b) {
  int64_t t[31] = {0};
  for (int i = 0; i < 16; i++)
    for (int j = 0; j < 16; j++)
      t[i + j] += a[i] * b[j];
  for (int i = 0; i < 15; i++)
    t[i] += 38 * t[i + 16];
  for (int i = 0; i < 16; i++)
    o[i] = t[i];
  car(o);
  car(o);
}
void sq(int64_t *o, const int64_t *a) { mul(o, a, a); }
void inv(int64_t *o, const int64_t *i) {
  int64_t c[16];
  for (int a = 0; a < 16; a++)
    c[a] = i[a];
  for (int a = 253; a >= 0; a--) {
    sq(c, c);
    if (a != 2 && a != 4)
      mul(c, c, i);
  }
  for (int a = 0; a < 16; a++)
    o[a] = c[a];
}
}  // namespace

void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]) {
  uint8_t z[32];
  int64_t x[80];
  int64_t a[16], b[16], c[16], d[16], e[16], f[16];
  std::memcpy(z, scalar, 32);
  z[31] = uint8_t((scalar[31] & 127) | 64);
  z[0] &= 248;
  unpack(x, point);
  for (int i = 0; i < 16; i++) {
    b[i] = x[i];
    d[i] = a[i] = c[i] = 0;
  }
  a[0] = d[0] = 1;
  for (int i = 254; i >= 0; --i) {
    const int r = (z[i >> 3] >> (i & 7)) & 1;
    sel(a, b, r);
    sel(c, d, r);
    add(e, a, c);
    sub(a, a, c);
    add(c, b, d);
    sub(b, b, d);
    sq(d, e);
    sq(f, a);
    mul(a, c, a);
    mul(c, b, e);
    add(e, a, c);
    sub(a, a, c);
    sq(b, a);
    sub(c, d, f);
    mul(a, c, K121665);
    add(a, a, d);
    mul(c, c, a);
    mul(a, d, f);
    mul(d, b, x);
    sq(b, e);
    sel(a, b, r);
    sel(c, d, r);
  }
  for (int i = 0; i < 16; i++) {
    x[i + 16] = a[i];
    x[i + 32] = c[i];
  }
  inv(x + 32, x + 32);
  mul(x + 16, x + 16, x + 32);
  pack(out, x + 16);
  std::memset(z, 0, sizeof(z));
}

void x25519_base(uint8_t out[32], const uint8_t scalar[32]) {
  uint8_t nine[32] = {9};
  x25519(out, scalar, nine);
}

// ---------------------------------------------------------------- ChaCha20 (RFC 8439)
namespace {
inline uint32_t rotl(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }
inline uint32_t le32(const uint8_t *p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
#define QR(a, b, c, d) \
  a += b; d ^= a; d = rotl(d, 16); \
  c += d; b ^= c; b = rotl(b, 12); \
  a += b; d ^= a; d = rotl(d, 8); \
  c += d; b ^= c; b = rotl(b, 7);
void block(const uint32_t in[16], uint8_t out[64]) {
  uint32_t x[16];
  std::memcpy(x, in, sizeof(x));
  for (int i = 0; i < 10; i++) {
    QR(x[0], x[4], x[8], x[12]) QR(x[1], x[5], x[9], x[13]) QR(x[2], x[6], x[10], x[14])
    QR(x[3], x[7], x[11], x[15]) QR(x[0], x[5], x[10], x[15]) QR(x[1], x[6], x[11], x[12])
    QR(x[2], x[7], x[8], x[13]) QR(x[3], x[4], x[9], x[14])
  }
  for (int i = 0; i < 16; i++) {
    const uint32_t v = x[i] + in[i];
    out[4 * i] = uint8_t(v);
    out[4 * i + 1] = uint8_t(v >> 8);
    out[4 * i + 2] = uint8_t(v >> 16);
    out[4 * i + 3] = uint8_t(v >> 24);
  }
}
#undef QR
}  // namespace

void chacha20_xor(const uint8_t key[32], const uint8_t nonce[12], uint32_t counter, uint8_t *data, size_t len) {
  uint32_t st[16] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574};
  for (int i = 0; i < 8; i++)
    st[4 + i] = le32(key + 4 * i);
  st[12] = counter;
  for (int i = 0; i < 3; i++)
    st[13 + i] = le32(nonce + 4 * i);
  uint8_t ks[64];
  for (size_t off = 0; off < len; off += 64) {
    block(st, ks);
    const size_t n = len - off < 64 ? len - off : 64;
    for (size_t i = 0; i < n; i++)
      data[off + i] ^= ks[i];
    st[12]++;
  }
  std::memset(ks, 0, sizeof(ks));
}

bool same(const uint8_t *a, const uint8_t *b, size_t len) { return sha::equal_ct(a, b, len); }

// ---------------------------------------------------------------- keys
namespace {
void put_u64(std::vector<uint8_t> &v, uint64_t x) {
  for (int i = 0; i < 8; i++)
    v.push_back(uint8_t(x >> (8 * i)));
}
uint64_t get_u64(const uint8_t *p) {
  uint64_t x = 0;
  for (int i = 0; i < 8; i++)
    x |= uint64_t(p[i]) << (8 * i);
  return x;
}
Key hkey(const uint8_t *k, size_t klen, const std::vector<uint8_t> &msg) {
  return sha::hmac_sha256(k, klen, msg.data(), msg.size());
}
Key label(const Key &k, const char *what) {
  std::vector<uint8_t> m(what, what + std::strlen(what));
  return hkey(k.data(), k.size(), m);
}
}  // namespace

Key pairing_key(const uint8_t shared[32], uint64_t id_a, const uint8_t pub_a[32], uint64_t id_b,
                const uint8_t pub_b[32]) {
  const bool a_first = id_a < id_b || (id_a == id_b && std::memcmp(pub_a, pub_b, 32) < 0);
  std::vector<uint8_t> m;
  const char *tag = "smoker-pair-v1";
  m.insert(m.end(), tag, tag + std::strlen(tag));
  put_u64(m, a_first ? id_a : id_b);
  m.insert(m.end(), a_first ? pub_a : pub_b, (a_first ? pub_a : pub_b) + 32);
  put_u64(m, a_first ? id_b : id_a);
  m.insert(m.end(), a_first ? pub_b : pub_a, (a_first ? pub_b : pub_a) + 32);
  return hkey(shared, 32, m);
}

Key pairing_commit(const uint8_t pub[32]) {
  std::vector<uint8_t> m;
  const char *tag = "smoker-pair-commit-v1";
  m.insert(m.end(), tag, tag + std::strlen(tag));
  m.insert(m.end(), pub, pub + 32);
  return sha::sha256(m.data(), m.size());
}

uint32_t pairing_code(const Key &k) {
  const Key c = label(k, "smoker-pair-code");
  return (uint32_t(c[0]) | uint32_t(c[1]) << 8 | uint32_t(c[2]) << 16 | uint32_t(c[3]) << 24) % 1000000;
}

void Channel::start(const Key &k, uint64_t my_id, const Nonce &my_nonce, uint64_t peer_id, const Nonce &peer_nonce) {
  // The lower id's nonce first, so both sides derive the same material; each direction has its own keys.
  const bool me_low = my_id < peer_id || (my_id == peer_id && std::memcmp(my_nonce.data(), peer_nonce.data(), 16) < 0);
  std::vector<uint8_t> m;
  const char *tag = "smoker-peer-v1";
  m.insert(m.end(), tag, tag + std::strlen(tag));
  const Nonce &lo = me_low ? my_nonce : peer_nonce, &hi = me_low ? peer_nonce : my_nonce;
  m.insert(m.end(), lo.begin(), lo.end());
  m.insert(m.end(), hi.begin(), hi.end());
  const Key mat = hkey(k.data(), k.size(), m);
  const Key lo_enc = label(mat, "enc-lo"), lo_mac = label(mat, "mac-lo");
  const Key hi_enc = label(mat, "enc-hi"), hi_mac = label(mat, "mac-hi");
  this->send_enc_ = me_low ? lo_enc : hi_enc;
  this->send_mac_ = me_low ? lo_mac : hi_mac;
  this->recv_enc_ = me_low ? hi_enc : lo_enc;
  this->recv_mac_ = me_low ? hi_mac : lo_mac;
  this->send_ctr_ = 0;
  this->recv_next_ = 0;
  this->started_ = true;
}

std::vector<uint8_t> Channel::seal(const uint8_t *data, size_t len) {
  std::vector<uint8_t> out;
  if (!this->started_)
    return out;
  out.reserve(len + OVERHEAD);
  out.push_back('S');
  const uint64_t ctr = this->send_ctr_++;
  put_u64(out, ctr);
  const size_t at = out.size();
  out.insert(out.end(), data, data + len);
  uint8_t nonce[12] = {0};
  std::memcpy(nonce + 4, out.data() + 1, 8);
  chacha20_xor(this->send_enc_.data(), nonce, 1, out.data() + at, len);
  const Key tag = sha::hmac_sha256(this->send_mac_.data(), 32, out.data(), out.size());
  out.insert(out.end(), tag.begin(), tag.begin() + TAG);
  return out;
}

bool Channel::open(const uint8_t *body, size_t len, std::string &out) {
  if (!this->started_ || len < OVERHEAD || body[0] != 'S')
    return false;
  const Key tag = sha::hmac_sha256(this->recv_mac_.data(), 32, body, len - TAG);
  if (!same(tag.data(), body + len - TAG, TAG))
    return false;
  const uint64_t ctr = get_u64(body + 1);
  if (ctr < this->recv_next_)
    return false;  // replayed or reordered
  this->recv_next_ = ctr + 1;
  uint8_t nonce[12] = {0};
  std::memcpy(nonce + 4, body + 1, 8);
  std::string plain(reinterpret_cast<const char *>(body + 9), len - OVERHEAD);
  chacha20_xor(this->recv_enc_.data(), nonce, 1, reinterpret_cast<uint8_t *>(&plain[0]), plain.size());
  out.swap(plain);
  return true;
}

// ---------------------------------------------------------------- framing
bool FrameReader::feed(const uint8_t *data, size_t len) {
  this->buf_.insert(this->buf_.end(), data, data + len);
  if (this->buf_.size() >= 2) {
    const size_t want = size_t(this->buf_[0]) | size_t(this->buf_[1]) << 8;
    if (want > MAX_FRAME)
      return false;
  }
  return true;
}

bool FrameReader::next(std::vector<uint8_t> &body) {
  if (this->buf_.size() < 2)
    return false;
  const size_t want = size_t(this->buf_[0]) | size_t(this->buf_[1]) << 8;
  if (want > MAX_FRAME || this->buf_.size() < 2 + want)
    return false;
  body.assign(this->buf_.begin() + 2, this->buf_.begin() + 2 + want);
  this->buf_.erase(this->buf_.begin(), this->buf_.begin() + 2 + want);
  return true;
}

std::vector<uint8_t> frame(const std::vector<uint8_t> &body) {
  std::vector<uint8_t> out;
  out.reserve(body.size() + 2);
  out.push_back(uint8_t(body.size()));
  out.push_back(uint8_t(body.size() >> 8));
  out.insert(out.end(), body.begin(), body.end());
  return out;
}

// ---------------------------------------------------------------- the grill link
LinkAction link_action(const LinkInputs &in) {
  if (in.i_companion)
    return LinkAction::HOLD_OFF;  // no link of its own, ever: the paired controller is the brains
  if (!in.peer_online)
    return LinkAction::CONNECT;  // alone: this unit is the controller
  // Which of the two should hold the link when both could: the preferred one, else the lower id.
  const bool i_first = in.i_prefer != in.peer_prefers ? in.i_prefer : in.i_win_tie;
  if (in.i_have_link) {
    if (in.peer_has_link)
      return i_first ? LinkAction::CONNECT : LinkAction::RELEASE;  // can't both hold it: the second lets go
    // Hand back to the preferred unit once it has been up a while, between program steps, and not again soon after
    // a hand-back that didn't take (the peer couldn't reach the grill and this unit took it back).
    const bool released_lately = in.released_ms < 10 * 60000;
    if (in.peer_prefers && !in.i_prefer && in.peer_up_ms >= HANDBACK_AFTER_MS && !in.cook_busy && !released_lately)
      return LinkAction::RELEASE;
    return LinkAction::CONNECT;
  }
  if (in.peer_has_link)
    return LinkAction::HOLD_OFF;
  if (in.released_ms < RELEASE_HOLD_MS)
    return LinkAction::HOLD_OFF;  // just let go: the peer's turn
  if (i_first || in.neither_ms >= PEER_GRACE_MS)
    return LinkAction::CONNECT;
  return LinkAction::HOLD_OFF;
}

bool take_record(const RecordInputs &in) {
  if (!in.snapshot)
    return true;
  if (in.journal && !in.known_here)
    return !in.remote_empty;
  return in.remote_epoch > in.local_epoch || (in.remote_epoch == in.local_epoch && in.this_follows);
}

}  // namespace peer
}  // namespace esphome
