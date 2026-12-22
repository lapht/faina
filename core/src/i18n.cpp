// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/i18n.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

#include "faina/text.hpp"

namespace fs = std::filesystem;

namespace faina::i18n {

namespace {

void flatten(const nlohmann::json& j, const std::string& prefix, std::map<std::string, std::string>& out) {
  if (j.is_object()) {
    for (auto it = j.begin(); it != j.end(); ++it) flatten(it.value(), prefix.empty() ? it.key() : prefix + "." + it.key(), out);
  } else if (j.is_string()) {
    out[prefix] = j.get<std::string>();
  }
}

bool loadDir(const std::string& dir, std::map<std::string, std::string>& out) {
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) return false;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    if (!e.is_regular_file() || e.path().extension() != ".json") continue;
    std::ifstream in(e.path(), std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    flattenJson(ss.str(), e.path().stem().string(), out);
  }
  return true;
}

}  // namespace

bool flattenJson(const std::string& text, const std::string& prefix, std::map<std::string, std::string>& out) {
  auto j = nlohmann::json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return false;
  flatten(j, prefix, out);
  return true;
}

bool Catalog::load(const std::string& i18nDir, const std::string& locale) {
  reference_.clear();
  current_.clear();
  locale_ = locale;
  bool ok = loadDir(i18nDir + "/" + kReferenceLocale, reference_);
  if (locale != kReferenceLocale) loadDir(i18nDir + "/" + locale, current_);
  return ok;
}

bool Catalog::loadFromStrings(const std::map<std::string, std::string>& reference,
                              const std::map<std::string, std::string>& current) {
  reference_.clear();
  current_.clear();
  bool ok = true;
  for (const auto& kv : reference) ok = flattenJson(kv.second, kv.first, reference_) && ok;
  for (const auto& kv : current) ok = flattenJson(kv.second, kv.first, current_) && ok;
  return ok;
}

bool Catalog::has(const std::string& key) const { return current_.count(key) || reference_.count(key); }

std::string Catalog::raw(const std::string& key) const {
  if (auto it = current_.find(key); it != current_.end()) return it->second;
  if (auto it = reference_.find(key); it != reference_.end()) return it->second;
  return key;
}

std::string Catalog::tr(const std::string& key, const Params& params) const { return format(raw(key), params); }

std::string format(const std::string& pattern, const Params& params) {
  std::string out;
  out.reserve(pattern.size());
  for (std::size_t i = 0; i < pattern.size(); ++i) {
    char c = pattern[i];
    if (c == '{' && i + 1 < pattern.size() && pattern[i + 1] == '{') {
      out += '{';
      ++i;
    } else if (c == '}' && i + 1 < pattern.size() && pattern[i + 1] == '}') {
      out += '}';
      ++i;
    } else if (c == '{') {
      std::size_t close = pattern.find('}', i);
      if (close == std::string::npos) {
        out.append(pattern, i, std::string::npos);
        break;
      }
      std::string name = pattern.substr(i + 1, close - i - 1);
      bool found = false;
      for (const auto& kv : params) {
        if (kv.first == name) {
          out += kv.second;
          found = true;
          break;
        }
      }
      if (!found) out.append(pattern, i, close - i + 1);
      i = close;
    } else {
      out += c;
    }
  }
  return out;
}

bool placeholders(const std::string& pattern, std::vector<std::string>& out) {
  std::set<std::string> names;
  for (std::size_t i = 0; i < pattern.size(); ++i) {
    char c = pattern[i];
    if ((c == '{' || c == '}') && i + 1 < pattern.size() && pattern[i + 1] == c) {
      ++i;
      continue;
    }
    if (c == '}') return false;
    if (c == '{') {
      std::size_t close = pattern.find('}', i);
      if (close == std::string::npos) return false;
      std::string name = pattern.substr(i + 1, close - i - 1);
      if (name.empty() || name.find('{') != std::string::npos) return false;
      names.insert(name);
      i = close;
    }
  }
  out.assign(names.begin(), names.end());
  return true;
}

std::string resolveLocale(const std::string& requested, const std::vector<std::string>& available) {
  std::string r = requested;
  auto dot = r.find('.');
  if (dot != std::string::npos) r = r.substr(0, dot);
  auto at = r.find('@');
  if (at != std::string::npos) r = r.substr(0, at);
  std::replace(r.begin(), r.end(), '_', '-');
  auto has = [&](const std::string& x) {
    return std::any_of(available.begin(), available.end(), [&](const std::string& a) { return iequals(a, x); });
  };
  auto canonical = [&](const std::string& x) {
    for (const auto& a : available)
      if (iequals(a, x)) return a;
    return x;
  };
  if (!r.empty() && has(r)) return canonical(r);
  std::string lang = r.substr(0, r.find('-'));
  if (!lang.empty() && has(lang)) return canonical(lang);
  // "en" -> "en-US"; any "xx" -> first "xx-*" available.
  for (const auto& a : available)
    if (!lang.empty() && startsWithIcase(a, lang + "-")) return a;
  return kReferenceLocale;
}

}  // namespace faina::i18n
