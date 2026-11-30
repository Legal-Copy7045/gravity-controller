#pragma once
// "Does this text hold a link?" for an AI's cook program, whose step notifications go straight to the owner's phone
// (phones turn web addresses into tappable links). A link is http:/https:, anything with ://, www., or a bare domain:
// labels joined by dots where a label with a letter in it is followed by a top-level domain of 2+ letters, written all
// lower or all upper case (example.co, t.co/x, m.evil.com, brisket-tips.live, SMOKE.SHOP). Phones link any real
// top-level domain, so there is no list of them. Not links: "2.5h", "225.0", "e.g.", and a sentence joined to the next
// without a space ("foil.Be ready", "165F.Then"), because the word after the dot is capitalised. A lower-case run-on
// ("rest.then slice") does count: the plan is refused, which is the safe side.
// Fullwidth and ideographic dots (。．｡) count as dots. The Home Assistant package uses the same rule as a regular
// expression (homeassistant/packages/smoker.yaml); tests/link_cases.txt holds the cases both must agree on.
#include <cctype>
#include <string>
#include <vector>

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

inline bool has_link(const std::string &text) {
  const std::string t = normalise_dots_(text);
  std::string low = t;
  for (char &c : low) c = char(std::tolower(static_cast<unsigned char>(c)));
  if (low.find("http:") != std::string::npos || low.find("https:") != std::string::npos ||
      low.find("://") != std::string::npos || low.find("www.") != std::string::npos)
    return true;
  auto alpha = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; };
  auto label_char = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '-'; };
  auto tok_char = [&](char c) { return label_char(c) || c == '_' || c == '.'; };
  for (size_t i = 0; i < t.size();) {
    if (!tok_char(t[i])) { i++; continue; }
    size_t j = i;
    while (j < t.size() && tok_char(t[j])) j++;
    // The run's labels, split at the dots.
    std::vector<std::string> seg(1);
    for (size_t k = i; k < j; k++) {
      if (t[k] == '.') seg.emplace_back();
      else seg.back() += t[k];
    }
    bool prefix_ok = true;  // every label so far is non-empty and made of letters, digits and '-'
    for (size_t k = 0; k + 1 < seg.size() && prefix_ok; k++) {
      for (char c : seg[k]) prefix_ok = prefix_ok && label_char(c);
      prefix_ok = prefix_ok && !seg[k].empty();
      if (!prefix_ok) break;
      bool letter = false;
      for (char c : seg[k]) letter = letter || alpha(c);
      const std::string &tld = seg[k + 1];
      bool lower = tld.size() >= 2, upper = tld.size() >= 2;
      for (char c : tld) {
        lower = lower && std::islower(static_cast<unsigned char>(c));
        upper = upper && std::isupper(static_cast<unsigned char>(c));
      }
      if (letter && (lower || upper)) return true;
    }
    i = j;
  }
  return false;
}

}  // namespace links
