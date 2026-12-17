#pragma once
// The grill photo kept on the controller (standalone_photo.cpp): the parts that are plain C++, unit tested in
// tests/test_core.cpp. Which bytes count as a photo, which address the controller may fetch Home Assistant's from, and
// how it travels to a paired unit in pieces (and is put together again, checked whole before it's kept).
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

// Home Assistant's photo at a home-network address: http(s), a local host (local_url.h: a private address or a
// home-network name; never credentials), Home Assistant's photo path, nothing odd in it.
inline bool ha_url_ok(const std::string &url) {
  if (url.size() > 255 || !(url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0)) return false;
  for (char c : url)
    if (static_cast<unsigned char>(c) <= ' ' || c == '#' || c == '\\' || static_cast<unsigned char>(c) >= 0x7f) return false;
  if (!local_url::is_local(url)) return false;
  const size_t a = url.find("://") + 3, p = url.find('/', a);
  return p != std::string::npos && url.compare(p, sizeof(HA_PATH) - 1, HA_PATH) == 0;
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
