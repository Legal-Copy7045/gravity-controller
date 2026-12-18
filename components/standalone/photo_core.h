#pragma once
// The grill photo kept on the controller (standalone_photo.cpp): the parts that are plain C++, unit tested in
// tests/test_core.cpp. Which bytes count as a photo, which address the controller may fetch Home Assistant's from, and
// how it travels to a paired unit in pieces (and is put together again, checked whole before it's kept).
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>

#include "local_url.h"

namespace photo_core {

static constexpr size_t MAX = 128 * 1024;  // the most the controller keeps
static constexpr size_t PIECE = 12000;     // one piece on the paired link (a sealed frame holds 16 KB)
static constexpr size_t HEADER = 12;
static constexpr char HA_PATH[] = "/api/smoker/grill_photo/image/";

inline uint32_t fnv(const std::string &b) {
  uint32_t h = 2166136261u;
  for (unsigned char c : b) h = (h ^ c) * 16777619u;
  return h ? h : 1;
}

// JPEG, PNG or WebP by its first bytes; nullptr for anything else.
inline const char *image_type(const std::string &b) {
  const auto *u = reinterpret_cast<const unsigned char *>(b.data());
  if (b.size() >= 3 && u[0] == 0xFF && u[1] == 0xD8 && u[2] == 0xFF) return "image/jpeg";
  if (b.size() >= 8 && std::memcmp(b.data(), "\x89PNG\r\n\x1a\n", 8) == 0) return "image/png";
  if (b.size() >= 12 && std::memcmp(b.data(), "RIFF", 4) == 0 && std::memcmp(b.data() + 8, "WEBP", 4) == 0)
    return "image/webp";
  return nullptr;
}

// Home Assistant's photo at a home-network address, and nothing else: http(s); a host[:port] of letters, digits, dots
// and hyphens that local_url.h counts as local (a private address or a home-network name; no credentials); the path
// exactly /api/smoker/grill_photo/image/<32 hex>; and only the query parameters v, c and size, with plain values.
inline bool ha_url_ok(const std::string &url) {
  if (url.size() > 255) return false;
  size_t a;
  if (url.rfind("http://", 0) == 0) a = 7;
  else if (url.rfind("https://", 0) == 0) a = 8;
  else return false;
  const size_t p = url.find('/', a);
  if (p == std::string::npos || p == a) return false;
  const std::string auth = url.substr(a, p - a);
  const size_t colon = auth.find(':');
  const std::string host = auth.substr(0, colon), port = colon == std::string::npos ? "" : auth.substr(colon + 1);
  if (host.empty() || host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") !=
                          std::string::npos)
    return false;
  if (colon != std::string::npos &&
      (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos))
    return false;
  if (!local_url::is_local(url.substr(0, p))) return false;
  constexpr size_t L = sizeof(HA_PATH) - 1;
  if (url.compare(p, L, HA_PATH) != 0) return false;
  const size_t k = p + L, q = k + 32;
  if (url.size() < q) return false;
  for (size_t i = k; i < q; i++)
    if (!std::isxdigit(static_cast<unsigned char>(url[i])) || std::isupper(static_cast<unsigned char>(url[i])))
      return false;
  if (url.size() == q) return true;
  if (url[q] != '?') return false;
  size_t i = q + 1;
  while (true) {  // name=value pairs: v, c or size, each value [0-9a-z]+
    const size_t amp = url.find('&', i), end = amp == std::string::npos ? url.size() : amp;
    const std::string pair = url.substr(i, end - i);
    const size_t eq = pair.find('=');
    if (eq == std::string::npos) return false;
    const std::string name = pair.substr(0, eq), value = pair.substr(eq + 1);
    if (name != "v" && name != "c" && name != "size") return false;
    if (value.empty() || value.size() > 20 || value.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz") != std::string::npos)
      return false;
    if (amp == std::string::npos) return true;
    i = amp + 1;
  }
}

inline uint32_t pieces_for(uint32_t size) { return size ? uint32_t((size + PIECE - 1) / PIECE) : 1; }

static inline void put32(std::string &s, uint32_t v) {
  for (int i = 0; i < 4; i++) s += char((v >> (8 * i)) & 0xff);
}
static inline uint32_t get32(const char *p) {
  uint32_t v = 0;
  for (int i = 0; i < 4; i++) v |= uint32_t(static_cast<unsigned char>(p[i])) << (8 * i);
  return v;
}

// Piece `key` of the photo: [version 1][from_ha][pieces][this piece][id][size] + its bytes. No photo (empty): piece 0
// alone, size 0. False when there's no such piece.
inline bool piece(const std::string &photo, uint32_t id, bool from_ha, uint32_t key, std::string &out) {
  const uint32_t size = photo.empty() ? 0 : uint32_t(photo.size()), n = pieces_for(size);
  if (key >= n) return false;
  out.clear();
  out += char(1);
  out += char(from_ha ? 1 : 0);
  out += char(n);
  out += char(key);
  put32(out, size ? id : 0);
  put32(out, size);
  if (size) out.append(photo, size_t(key) * PIECE, PIECE);
  return true;
}

// Puts a photo together from its pieces (in any order). add(): 1 = complete (take()), 0 = more to come, -1 = refused.
struct Assembler {
  std::string buf;
  uint32_t id{0}, have{0};
  uint8_t from_ha{0};
  bool removed{false};  // the piece said: no photo

  int add(uint32_t key, const std::string &b, uint32_t current_id) {
    removed = false;
    if (b.size() < HEADER || b[0] != 1) return -1;
    const uint8_t ha = b[1] ? 1 : 0, n = uint8_t(b[2]), k = uint8_t(b[3]);
    const uint32_t pid = get32(b.data() + 4), size = get32(b.data() + 8);
    if (k != key) return -1;
    if (size == 0) {
      if (key != 0 || b.size() != HEADER || pid != 0) return -1;
      removed = true;
      return 1;
    }
    if (size > MAX || n != pieces_for(size) || k >= n || pid == 0) return -1;
    const size_t at = size_t(k) * PIECE, len = size - at < PIECE ? size - at : PIECE;
    if (b.size() != HEADER + len) return -1;
    if (pid == current_id) return 0;  // already here
    if (id != pid || buf.size() != size) {
      buf.assign(size, '\0');
      id = pid;
      have = 0;
    }
    std::memcpy(&buf[at], b.data() + HEADER, len);
    have |= 1u << k;
    from_ha = ha;
    if (have != (1u << n) - 1) return 0;
    return fnv(buf) == id && image_type(buf) != nullptr ? 1 : -1;
  }
  // The finished photo (and the assembler starts over).
  std::string take() {
    std::string out;
    out.swap(buf);
    id = 0;
    have = 0;
    return out;
  }
};

}  // namespace photo_core
