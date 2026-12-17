// Smoker display: small LVGL helpers for the lambdas in smoker-display.yaml.
#pragma once

#include <string>
#include "lvgl.h"

namespace smoker_display {

inline lv_obj_t *obj(void *o) { return static_cast<lv_obj_t *>(o); }

// Sets a label's text only when it changed (setting it redraws the label).
inline void set_text(void *o, const std::string &s) {
  const char *cur = lv_label_get_text(obj(o));
  if (cur == nullptr || s != cur) lv_label_set_text(obj(o), s.c_str());
}
inline void shown(void *o, bool on) {
  if (on == !lv_obj_is_hidden(obj(o))) return;
  lv_obj_set_hidden(obj(o), !on);
}
inline void ink(void *o, uint32_t rgb) { lv_obj_set_style_text_color(obj(o), lv_color_hex(rgb), 0); }
inline void fill(void *o, uint32_t rgb) { lv_obj_set_style_bg_color(obj(o), lv_color_hex(rgb), 0); }

// The palette (the mock-ups' colours).
namespace colour {
constexpr uint32_t TEXT = 0xF2F0EC, MUTED = 0xA7AAB1, EMBER = 0xF08A3C, GOOD = 0x5BC08A, ALERT = 0xB3261E,
                   CARD = 0x23252A, BUTTON = 0x34373E, GROUND = 0x16171A;
}  // namespace colour

}  // namespace smoker_display
