// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Translation catalog compatible with borealis (resources/i18n/<locale>/<file>.json).
// Keys are dotted: "finding.telnet_open.title" is file finding.json, path
// telnet_open -> title (borealis: "finding/telnet_open/title"_i18n).
// Placeholders are named, fmt-style: "{port}"; "{{" and "}}" are literal braces.

#include <map>
#include <string>
#include <vector>

#include "faina/message.hpp"

namespace faina::i18n {

constexpr const char* kReferenceLocale = "en-US";

class Catalog {
 public:
  // Loads the reference locale and, if different, `locale`. Missing keys in
  // `locale` fall back to English, then to the key itself.
  bool load(const std::string& i18nDir, const std::string& locale);
  // Loads from in-memory JSON documents: {file stem -> JSON text}.
  bool loadFromStrings(const std::map<std::string, std::string>& reference, const std::map<std::string, std::string>& current);

  bool has(const std::string& key) const;
  std::string raw(const std::string& key) const;
  std::string tr(const std::string& key, const Params& params = {}) const;
  std::string tr(const Message& m) const { return tr(m.id, m.params); }
  const std::string& locale() const { return locale_; }

 private:
  std::map<std::string, std::string> reference_, current_;  // flattened dotted keys
  std::string locale_ = kReferenceLocale;
};

// Substitutes {name} placeholders; unknown placeholders are left as-is.
std::string format(const std::string& pattern, const Params& params);
// Placeholder names used in a pattern (sorted, unique). Returns false on unbalanced braces.
bool placeholders(const std::string& pattern, std::vector<std::string>& out);

// Normalizes "it_IT.UTF-8", "it-IT", "en" ... to a borealis locale code
// among `available`; falls back to en-US.
std::string resolveLocale(const std::string& requested, const std::vector<std::string>& available);

// Flattens a JSON document into dotted keys under `prefix`. Exposed for the
// translation checker tests.
bool flattenJson(const std::string& jsonText, const std::string& prefix, std::map<std::string, std::string>& out);

}  // namespace faina::i18n
