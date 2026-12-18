// Your grill photo, kept on the controller itself, so the device page shows it with or without Home Assistant.
//
//  - Upload it on the device page (Setup › Grill photo): the page shrinks it first (at most 1280 px, under 128 KB).
//  - Or upload it on the Smoker dashboard in Home Assistant: the dashboard leaves the photo's home-network address in
//    "Grill photo URL", and the controller fetches a small copy of it from there (only from the home network, only
//    Home Assistant's photo path). Removed there: removed here too, unless this one was uploaded on a unit's page.
//  - A paired unit (docs/two-units.md) gets the same photo in pieces over the sealed link; the newest one wins.
//
// Stored in its own flash namespace ("smoker_photo"), not as an ESPHome preference record. Only JPEG, PNG or WebP is
// kept (checked by its first bytes) and it is served as an image with "nosniff", never as a page.

#include "standalone.h"

#include <cstring>

#include "ai_photo.h"
#include "photo_core.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#ifdef USE_TEXT
#include "esphome/components/text/text.h"
#endif
#ifdef USE_ESP32
#include <esp_heap_caps.h>
#include <nvs.h>
#endif

namespace esphome {
namespace standalone {

static const char *const TAG = "standalone.photo";
static const char *const NVS_NS = "smoker_photo";
static const uint32_t PHOTO_CHECK_MS = 10000;    // looks at "Grill photo URL" this often
static const uint32_t PHOTO_RETRY_MS = 600000;   // a fetch that failed: again in 10 min

using photo_core::fnv;
using photo_core::image_type;

void Standalone::setup_photo_() {
#ifdef USE_ESP32
  nvs_handle_t h;
  if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;  // none yet
  PhotoMeta m{};
  size_t n = sizeof(m);
  if (nvs_get_blob(h, "meta", &m, &n) == ESP_OK && n == sizeof(m) && m.version == 1) {
    size_t sz = 0;
    std::string b;
    // Only into PSRAM (never the internal RAM Wi-Fi and Bluetooth need): no PSRAM free, no photo.
    if (m.size > 0 && m.size <= PHOTO_MAX && nvs_get_blob(h, "img", nullptr, &sz) == ESP_OK && sz == m.size &&
        heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) > sz + 4096) {
      b.resize(sz);
      if (nvs_get_blob(h, "img", &b[0], &sz) != ESP_OK || fnv(b) != m.id || image_type(b) == nullptr) b.clear();
    }
    std::lock_guard<std::mutex> g(this->photo_lock_);
    if (!b.empty()) {
      this->photo_ = std::move(b);
      this->pmeta_ = m;
    } else {
      // Not loaded (no PSRAM free, or a damaged copy): url_hash stays 0, so Home Assistant's photo is fetched again.
      this->pmeta_ = PhotoMeta{};
    }
  }
  nvs_close(h);
  if (this->pmeta_.id) ESP_LOGI(TAG, "Grill photo: %u bytes", unsigned(this->pmeta_.size));
#endif
}

void Standalone::photo_store_() {
  std::string b;
  PhotoMeta m;
  {
    std::lock_guard<std::mutex> g(this->photo_lock_);
    b = this->photo_;
    m = this->pmeta_;
  }
#ifdef USE_ESP32
  nvs_handle_t h;
  if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
    ESP_LOGW(TAG, "Couldn't open the photo's flash space");
    return;
  }
  // The old one goes first, so a new one fits; then the new one only if there's room for it with plenty left over
  // for the journal and settings (they share this flash).
  nvs_erase_key(h, "img");
  bool ok = true;
  if (!b.empty()) {
    nvs_stats_t st{};
    const size_t need = b.size() / 32 + b.size() / 4000 + 4 + 1024;  // its entries, plus 32 KB to spare
    if (nvs_get_stats(nullptr, &st) != ESP_OK || st.free_entries < need) {
      ESP_LOGW(TAG, "Not enough room in flash for the grill photo (%u bytes): shown until the next restart only",
               unsigned(b.size()));
      ok = false;
    } else if (nvs_set_blob(h, "img", b.data(), b.size()) != ESP_OK) {
      ESP_LOGW(TAG, "Couldn't save the grill photo");
      ok = false;
    }
  }
  if (!ok) {  // remember the address it came from, not a photo that isn't there
    PhotoMeta none{};
    none.url_hash = m.url_hash;
    m = none;
  }
  nvs_set_blob(h, "meta", &m, sizeof(m));
  nvs_commit(h);
  nvs_close(h);
  this->photo_stored_ = ok;
  ESP_LOGI(TAG, b.empty() ? "Grill photo removed" : ok ? "Grill photo saved (%u bytes)" : "Grill photo not saved",
           unsigned(b.size()));
#else
  this->photo_stored_ = true;
#endif
}

std::string Standalone::photo_bytes(const char *&type) {
  std::lock_guard<std::mutex> g(this->photo_lock_);
  type = image_type(this->photo_);
  if (type == nullptr) return std::string();
  return this->photo_;
}

void Standalone::photo_mark_(uint32_t chunks) {
  if (chunks == 0) chunks = 1;
  for (uint32_t i = 0; i < chunks; i++) this->sync_mark_('G', i);
}

bool Standalone::photo_install_(std::string bytes, bool from_ha, uint32_t url_hash, bool tell_peer, std::string &why) {
  if (bytes.empty() || bytes.size() > PHOTO_MAX) { why = "Keep the photo under 128 KB (the page shrinks it)"; return false; }
  if (image_type(bytes) == nullptr) { why = "Not a JPEG, PNG or WebP photo"; return false; }
  const uint32_t id = fnv(bytes), size = uint32_t(bytes.size());
  {
    std::lock_guard<std::mutex> g(this->photo_lock_);
    if (url_hash != 0) this->pmeta_.url_hash = url_hash;
    if (this->pmeta_.id == id) {  // the same photo: only where it came from may have changed
      this->pmeta_.from_ha = from_ha;
      this->photo_save_ = true;
      return true;
    }
    this->photo_ = std::move(bytes);
    this->pmeta_.id = id;
    this->pmeta_.size = size;
    this->pmeta_.from_ha = from_ha;
  }
  this->photo_save_ = true;
  if (tell_peer) {
    std::lock_guard<std::recursive_mutex> g(this->lock_);
    this->photo_mark_((size + PHOTO_CHUNK - 1) / PHOTO_CHUNK);
  }
  return true;
}

void Standalone::photo_clear_(bool tell_peer) {
  {
    std::lock_guard<std::mutex> g(this->photo_lock_);
    if (this->pmeta_.id == 0) return;
    this->photo_.clear();
    this->photo_.shrink_to_fit();
    const uint32_t keep = this->pmeta_.url_hash;
    this->pmeta_ = PhotoMeta{};
    this->pmeta_.url_hash = keep;
  }
  this->photo_save_ = true;
  if (tell_peer) {
    std::lock_guard<std::recursive_mutex> g(this->lock_);
    this->photo_mark_(1);
  }
}

// The device page: {"image": "<base64>"} (shrunk in the browser) or {"remove": true}. Needs the PIN (api()).
std::string Standalone::api_photo_(const std::string &body, int &status) {
  auto err = [&](int s, const char *m) -> std::string {
    status = s;
    return json::build_json([&](JsonObject o) { o["error"] = m; });
  };
  const std::string b64 = ai_photo::from_request(body);
  if (b64.empty()) {
    if (body.find("\"remove\"") == std::string::npos) return err(400, "Send a photo");
    this->photo_clear_(true);
    return "{\"ok\":true,\"photo\":null}";
  }
  if (b64.size() > (PHOTO_MAX / 3 + 1) * 4 || !ai_photo::is_base64(b64)) return err(400, "Not a photo (keep it under 128 KB)");
  std::string raw(b64.size() / 4 * 3, '\0');
  raw.resize(base64_decode(b64, reinterpret_cast<uint8_t *>(&raw[0]), raw.size()));
  std::string why;
  if (!this->photo_install_(std::move(raw), false, 0, true, why)) return err(400, why.c_str());
  return json::build_json([&](JsonObject o) {
    o["ok"] = true;
    char id[9];
    std::snprintf(id, sizeof(id), "%08x", unsigned(this->pmeta_.id));
    o["photo"] = id;
  }).c_str();
}

void Standalone::photo_fetched_(int code, std::string body) {
  const uint32_t for_hash = this->photo_fetch_for_;
  this->photo_fetching_ = false;
  std::string why;
  if (code == 200 && this->photo_install_(std::move(body), true, for_hash, true, why)) {
    ESP_LOGI(TAG, "Grill photo copied from Home Assistant");
    return;
  }
  if (code == 404 || code == 403 || code == 200) {
    // Not there (a newer upload changed its address), or not a photo: wait for the address to change.
    std::lock_guard<std::mutex> g(this->photo_lock_);
    this->pmeta_.url_hash = for_hash;
    this->photo_save_ = true;
    ESP_LOGW(TAG, "Home Assistant's grill photo: %s", code == 200 ? why.c_str() : "not found");
    return;
  }
  const uint32_t now = millis();
  this->photo_retry_at_ = now ? now : 1;
  ESP_LOGI(TAG, "Couldn't fetch Home Assistant's grill photo (HTTP %d): again in 10 min", code);
}

void Standalone::loop_photo_(uint32_t now) {
  if (this->photo_fetching_ || (this->photo_check_at_ != 0 && now - this->photo_check_at_ < PHOTO_CHECK_MS)) return;
  this->photo_check_at_ = now ? now : 1;
#ifdef USE_TEXT
  std::string url;
  bool found = false;
  for (auto *t : App.get_texts())
    if (t->get_name() == "Grill photo URL") {
      found = true;
      if (t->has_state()) url = t->state;
    }
  if (!found) return;
  uint32_t have_hash, have_id;
  bool from_ha;
  {
    std::lock_guard<std::mutex> g(this->photo_lock_);
    have_hash = this->pmeta_.url_hash;
    have_id = this->pmeta_.id;
    from_ha = this->pmeta_.from_ha != 0;
  }
  if (url.empty()) {
    if (have_hash == 0) return;
    // Removed in Home Assistant: so is its copy here (a photo uploaded on a unit's page stays).
    {
      std::lock_guard<std::mutex> g(this->photo_lock_);
      this->pmeta_.url_hash = 0;
    }
    this->photo_save_ = true;
    if (have_id && from_ha) this->photo_clear_(true);
    return;
  }
  const uint32_t h = fnv(url);
  if (h == have_hash) return;
  if (this->photo_retry_at_ != 0 && now - this->photo_retry_at_ < PHOTO_RETRY_MS) return;
  this->photo_retry_at_ = 0;
  if (!photo_core::ha_url_ok(url)) {
    // An address outside the home network (or not Home Assistant's photo): not fetched. The dashboard leaves its
    // home-network address here the next time it's opened.
    std::lock_guard<std::mutex> g(this->photo_lock_);
    this->pmeta_.url_hash = h;
    ESP_LOGI(TAG, "Grill photo URL isn't Home Assistant's photo on the home network: not copied");
    return;
  }
  this->photo_fetching_ = true;
  this->photo_fetch_for_ = h;
  // The small copy (at most 1280 px, under 128 KB): Home Assistant makes it for the controller.
  this->queue_({"photo", "GET", url + (url.find('?') == std::string::npos ? "?" : "&") + "size=small", "", "", {}});
#endif
}

// ---------------------------------------------------------------- the paired unit
// Record 'G', key = the piece's number (photo_core::piece). Piece 0 with size 0: no photo (removed).

bool Standalone::photo_sync_record_(uint32_t key, std::string &out) {
  std::lock_guard<std::mutex> g(this->photo_lock_);
  return photo_core::piece(this->pmeta_.id ? this->photo_ : std::string(), this->pmeta_.id, this->pmeta_.from_ha != 0,
                           key, out);
}

void Standalone::photo_sync_apply_(uint32_t key, const std::string &b) {
  uint32_t current;
  {
    std::lock_guard<std::mutex> g(this->photo_lock_);
    current = this->pmeta_.id;
  }
  const int r = this->photo_asm_.add(key, b, current);
  if (r < 0) {
    if (this->photo_asm_.have) ESP_LOGW(TAG, "The grill photo from the paired unit didn't check out: not kept");
    this->photo_asm_.take();
    return;
  }
  if (r == 0) return;
  if (this->photo_asm_.removed) {
    this->photo_clear_(false);
    return;
  }
  const bool ha = this->photo_asm_.from_ha != 0;
  std::string why;
  if (this->photo_install_(this->photo_asm_.take(), ha, 0, false, why)) ESP_LOGI(TAG, "Grill photo taken from the paired unit");
}

}  // namespace standalone
}  // namespace esphome
