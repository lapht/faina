// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Keyboard layouts for the USB Script Studio (#18). A USB keyboard sends key
// positions, not characters: the same key types "y" on a US host and "z" on a German
// one. A layout file (data/layouts/<id>.json, docs/LAYOUTS.md) says which key, with
// which modifiers, types each character on a host set to that layout. Faina cannot
// detect the host's layout: the user picks it before every preview or run.

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "faina/message.hpp"

namespace faina::script {

// One key press: modifier bits (see Modifier in script.hpp) and a HID usage.
struct Stroke {
  std::uint8_t modifiers = 0;
  std::uint8_t usage = 0;
  bool operator==(const Stroke& o) const { return modifiers == o.modifiers && usage == o.usage; }
  bool operator<(const Stroke& o) const {
    return modifiers != o.modifiers ? modifiers < o.modifiers : usage < o.usage;
  }
};

class Layout {
 public:
  // Parses a layout file. Errors: script.layout.<id> with params.
  static Result<Layout> parse(std::string_view json);

  const std::string& id() const { return id_; }
  // Name in a locale, falling back to en-US.
  std::string name(const std::string& locale) const;
  std::string hosts(const std::string& locale) const;
  // Strokes typing c (more than one for a dead key), nullptr if the layout has none.
  const std::vector<Stroke>* find(char32_t c) const;
  bool declaredMissing(char32_t c) const;
  // What a host with this layout types for these strokes: the character, if any.
  std::optional<char32_t> charFor(const std::vector<Stroke>& strokes) const;
  // True if this stroke starts a dead-key sequence (types nothing by itself).
  bool startsSequence(const Stroke& s) const;
  const std::map<char32_t, std::vector<Stroke>>& chars() const { return chars_; }

 private:
  std::string id_;
  std::map<std::string, std::string> names_, hosts_;
  std::map<char32_t, std::vector<Stroke>> chars_;
  std::map<std::vector<Stroke>, char32_t> reverse_;
  std::vector<char32_t> missing_;
};

// "KeyA" -> 0x04 (W3C UI Events "code" names), 0 if unknown.
std::uint8_t keyCodeUsage(std::string_view code);
std::string usageKeyCode(std::uint8_t usage);
// "Shift+AltGr+KeyE" -> stroke; false if a part is unknown or the key is missing.
bool parseStroke(std::string_view spec, Stroke& out);
std::string strokeName(const Stroke& s);  // "Shift+AltGr+KeyE"

// Every *.json in dir, sorted by id. Files that do not parse are returned in errors.
std::vector<Layout> loadLayouts(const std::string& dir, std::vector<Message>* errors = nullptr);

}  // namespace faina::script
