#pragma once
// "Does this text hold a link?" for an AI's cook program, whose step notifications go straight to the owner's phone
// (phones turn web addresses into tappable links, whatever their case). A link is http:/https:, anything with ://,
// www., a dotted IP address followed by '/' or ':', or a bare domain: a label with a letter in it, a dot, and a
// top-level domain of 2+ letters (example.co, t.co/x, m.evil.com, a_b.evil.com, brisket-tips.live, Evil.Com/x).
// Phones link any real top-level domain, so there is no list to get past. The one exception is a sentence run on
// without a space whose next word is capitalised and has nothing after it ("foil.Be ready", "165F.Then"): that word
// isn't taken for a top-level domain unless it is a common one (Com, Net, Org, Shop...). A lower-case run-on ("rest.then
// slice") does count: the plan is refused, which is the safe side. Fullwidth and ideographic dots (。．｡) count as dots.
// The Home Assistant package uses the same rule as a regular expression (homeassistant/packages/smoker.yaml);
// tests/link_cases.txt holds the cases both must agree on.
#include <cctype>
#include <string>

namespace links {

inline std::string normalise_dots_(const std::string &text) {
  std::string t;
  t.reserve(text.size());
  for (size_t i = 0; i < text.size(); i++) {
    const unsigned char c = text[i];
    if (c == 0xE3 && i + 2 < text.size() && (unsigned char) text[i + 1] == 0x80 && (unsigned char) text[i + 2] == 0x82) {
      t += '.';  // U+3002 ideographic full stop
      i += 2;
    } else if (c == 0xEF && i + 2 < text.size() &&
               (((unsigned char) text[i + 1] == 0xBC && (unsigned char) text[i + 2] == 0x8E) ||    // U+FF0E fullwidth
                ((unsigned char) text[i + 1] == 0xBD && (unsigned char) text[i + 2] == 0xA1))) {  // U+FF61 halfwidth
      t += '.';
      i += 2;
    } else {
      t += char(c);
    }
  }
  return t;
}

// Real top-level domains that still count when capitalised after a run-on full stop ("Smoke.Shop", "Smoked.Recipes").
// Common sentence starters that are also domains (rest, watch, one, how, today...) are left out on purpose. Keep in
// step with the list in homeassistant/packages/smoker.yaml.
inline bool common_tld_(const std::string &lower) {
  static const char *const K[] = {"com", "net", "org", "io", "co", "uk", "us", "ca", "au", "de", "fr", "nl", "eu",
                                  "info", "biz", "app", "dev", "shop", "store", "site", "online", "xyz", "tv", "ly",
                                  "gl", "ai", "gg", "tk", "ru", "cn", "mx", "link", "click", "top", "club", "page",
                                  "live", "recipes", "guru", "kitchen", "food", "cooking", "restaurant", "pizza",
                                  "menu", "coffee", "wine", "beer", "farm", "market", "deals", "tips", "blog",
                                  "news", "media", "email", "chat", "social", "tech", "digital", "world", "life",
                                  "network", "website", "space", "fun", "win", "vip", "bid", "review", "reviews",
                                  "coupons", "sale", "shopping", "cheap", "discount", "gift", "buzz", "cool",
                                  "rocks", "ninja", "expert", "zone", "center", "direct", "express", "cash", "loan",
                                  "money", "bet", "casino", "game", "games", "video", "stream", "cloud", "host",
                                  "download", "icu", "cyou", "cfd", "sbs", "bond", "quest", "monster", "mobi",
                                  "name", "wtf", "lol", "fyi", "delivery", "catering", "bar", "cafe", "pro", "men"};
  for (const char *k : K)
    if (lower == k) return true;
  return false;
}

inline bool has_link(const std::string &text) {
  const std::string t = normalise_dots_(text);
  std::string low = t;
  for (char &c : low) c = char(std::tolower(static_cast<unsigned char>(c)));
  if (low.find("http:") != std::string::npos || low.find("https:") != std::string::npos ||
      low.find("://") != std::string::npos || low.find("www.") != std::string::npos)
    return true;
  auto alnum = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; };
  auto label_char = [&](char c) { return alnum(c) || c == '-'; };
  auto digit = [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; };
  const size_t n = t.size();
  // A dotted IP address (1.2.3.4, 1.2.3.4/x, 192.168.1.5:8080), not followed by more digits.
  for (size_t i = 0; i < n; i++) {
    if (!digit(t[i]) || (i > 0 && (label_char(t[i - 1]) || t[i - 1] == '.'))) continue;
    size_t j = i;
    int parts = 0;
    while (parts < 4) {
      size_t d = 0;
      while (j < n && digit(t[j]) && d < 4) { j++; d++; }
      if (d == 0 || d > 3) break;
      parts++;
      if (parts < 4) {
        if (j < n && t[j] == '.') j++;
        else break;
      }
    }
    if (parts == 4 && !(j < n && (digit(t[j]) || (t[j] == '.' && j + 1 < n && digit(t[j + 1]))))) return true;
  }
  // A bare domain: at every dot, the label just before it and the top-level domain just after it.
  for (size_t d = 1; d + 1 < n; d++) {
    if (t[d] != '.') continue;
    size_t s = d;
    while (s > 0 && label_char(t[s - 1])) s--;
    bool letter = false;
    for (size_t k = s; k < d; k++) letter = letter || std::isalpha(static_cast<unsigned char>(t[k]));
    if (!letter) continue;
    size_t e = d + 1;
    while (e < n && std::isalpha(static_cast<unsigned char>(t[e]))) e++;
    const size_t len = e - d - 1;
    if (len < 2) continue;
    if (e < n && (alnum(t[e]) || t[e] == '-' || t[e] == '_')) continue;  // "5h", "com_x": not a top-level domain
    bool lower = true, upper = true;
    for (size_t k = d + 1; k < e; k++) {
      lower = lower && std::islower(static_cast<unsigned char>(t[k]));
      upper = upper && std::isupper(static_cast<unsigned char>(t[k]));
    }
    bool capitalised = std::isupper(static_cast<unsigned char>(t[d + 1])) != 0;
    for (size_t k = d + 2; k < e; k++) capitalised = capitalised && std::islower(static_cast<unsigned char>(t[k]));
    const bool path = e < n && (t[e] == '/' || t[e] == ':' || t[e] == '?');
    if (lower || upper || path || !capitalised || common_tld_(low.substr(d + 1, len))) return true;
  }
  return false;
}

}  // namespace links
