#pragma once
// A Telegram bot token's shape (as @BotFather gives them): digits, ':', then letters, digits, '-' and '_'. The token goes
// into the request's address (bot<token>/sendMessage), so anything else is refused when it's saved: an address ESP-IDF
// can't read would be written to its log ("Error parse url ..."), token included.
#include <string>

namespace tgtoken {

inline bool telegram_token_ok(const std::string &t) {
  const size_t colon = t.find(':');
  if (colon == std::string::npos || colon == 0 || colon + 1 >= t.size()) return false;
  for (size_t i = 0; i < colon; i++)
    if (t[i] < '0' || t[i] > '9') return false;
  for (size_t i = colon + 1; i < t.size(); i++) {
    const char c = t[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
  }
  return true;
}

}  // namespace tgtoken
