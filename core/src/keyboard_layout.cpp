// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/keyboard_layout.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

#include "faina/script.hpp"
#include "faina/text.hpp"

namespace faina::script {

namespace {

struct Code {
  const char* name;
  std::uint8_t usage;
};
// HID keyboard page usages (HID Usage Tables 1.5, section 10) by W3C code name. On ISO
// keyboards the key left of Enter is "Backslash" too; it is sent as 0x31, which hosts
// treat like the ISO 0x32 ("IntlHash", kept for layouts that need it).
const Code kCodes[] = {
    {"KeyA", 0x04}, {"KeyB", 0x05}, {"KeyC", 0x06}, {"KeyD", 0x07}, {"KeyE", 0x08}, {"KeyF", 0x09},
    {"KeyG", 0x0A}, {"KeyH", 0x0B}, {"KeyI", 0x0C}, {"KeyJ", 0x0D}, {"KeyK", 0x0E}, {"KeyL", 0x0F},
    {"KeyM", 0x10}, {"KeyN", 0x11}, {"KeyO", 0x12}, {"KeyP", 0x13}, {"KeyQ", 0x14}, {"KeyR", 0x15},
    {"KeyS", 0x16}, {"KeyT", 0x17}, {"KeyU", 0x18}, {"KeyV", 0x19}, {"KeyW", 0x1A}, {"KeyX", 0x1B},
    {"KeyY", 0x1C}, {"KeyZ", 0x1D}, {"Digit1", 0x1E}, {"Digit2", 0x1F}, {"Digit3", 0x20},
    {"Digit4", 0x21}, {"Digit5", 0x22}, {"Digit6", 0x23}, {"Digit7", 0x24}, {"Digit8", 0x25},
    {"Digit9", 0x26}, {"Digit0", 0x27}, {"Enter", 0x28}, {"Tab", 0x2B}, {"Space", 0x2C},
    {"Minus", 0x2D}, {"Equal", 0x2E}, {"BracketLeft", 0x2F}, {"BracketRight", 0x30},
    {"Backslash", 0x31}, {"IntlHash", 0x32}, {"Semicolon", 0x33}, {"Quote", 0x34},
    {"Backquote", 0x35}, {"Comma", 0x36}, {"Period", 0x37}, {"Slash", 0x38},
    {"IntlBackslash", 0x64}, {"IntlRo", 0x87}, {"IntlYen", 0x89},
};

struct Mod {
  const char* name;
  std::uint8_t bit;
};
const Mod kLayoutMods[] = {{"Shift", kShift}, {"AltGr", kAltGr}, {"Alt", kAlt}, {"Ctrl", kCtrl}};

Result<Layout> fail(const char* id, Params p = {}) { return Result<Layout>::fail(std::string("script.layout.") + id, std::move(p)); }

}  // namespace

std::uint8_t keyCodeUsage(std::string_view code) {
  for (const auto& c : kCodes)
    if (code == c.name) return c.usage;
  return 0;
}

std::string usageKeyCode(std::uint8_t usage) {
  for (const auto& c : kCodes)
    if (usage == c.usage) return c.name;
  return "";
}

bool parseStroke(std::string_view spec, Stroke& out) {
  out = {};
  std::size_t pos = 0;
  while (true) {
    auto plus = spec.find('+', pos);
    std::string_view part = spec.substr(pos, plus == std::string_view::npos ? std::string_view::npos : plus - pos);
    if (plus == std::string_view::npos) {
      out.usage = keyCodeUsage(part);
      return out.usage != 0;
    }
    std::uint8_t bit = 0;
    for (const auto& m : kLayoutMods)
      if (part == m.name) bit = m.bit;
    if (!bit || (out.modifiers & bit)) return false;
    out.modifiers |= bit;
    pos = plus + 1;
  }
}

std::string strokeName(const Stroke& s) {
  std::string out;
  for (const auto& m : kLayoutMods)
    if (s.modifiers & m.bit) out += std::string(m.name) + "+";
  std::string code = usageKeyCode(s.usage);
  if (code.empty()) {
    std::string named = namedKeyName(s.usage);
    if (!named.empty()) {
      code = named;
    } else {
      char b[8];
      std::snprintf(b, sizeof(b), "0x%02X", s.usage);
      code = b;
    }
  }
  return out + code;
}

Result<Layout> Layout::parse(std::string_view json) {
  if (json.size() > 256 * 1024) return fail("too_big");
  auto j = nlohmann::json::parse(json, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return fail("not_json");
  Layout l;
  if (!j.contains("id") || !j["id"].is_string()) return fail("no_id");
  l.id_ = j["id"].get<std::string>();
  if (l.id_.empty() || l.id_.size() > 32) return fail("no_id");
  for (const char* field : {"name", "hosts"}) {
    if (!j.contains(field) || !j[field].is_object()) return fail("no_name", {{"layout", l.id_}});
    for (auto it = j[field].begin(); it != j[field].end(); ++it)
      if (it.value().is_string()) (std::string(field) == "name" ? l.names_ : l.hosts_)[it.key()] = it.value().get<std::string>();
  }
  if (!l.names_.count("en-US")) return fail("no_name", {{"layout", l.id_}});
  if (!j.contains("chars") || !j["chars"].is_object()) return fail("no_chars", {{"layout", l.id_}});
  for (auto it = j["chars"].begin(); it != j["chars"].end(); ++it) {
    std::u32string cps;
    int bad = 0;
    if (!decodeUtf8(it.key(), cps, bad) || cps.size() != 1)
      return fail("bad_char", {{"layout", l.id_}, {"char", sanitizeForDisplay(it.key(), 16)}});
    std::vector<Stroke> strokes;
    auto add = [&](const nlohmann::json& v) {
      Stroke s;
      if (!v.is_string() || !parseStroke(v.get<std::string>(), s)) return false;
      strokes.push_back(s);
      return true;
    };
    bool ok = true;
    if (it.value().is_array()) {
      if (it.value().empty() || it.value().size() > 4) ok = false;
      for (const auto& v : it.value()) ok = ok && add(v);
    } else {
      ok = add(it.value());
    }
    if (!ok)
      return fail("bad_stroke", {{"layout", l.id_}, {"char", sanitizeForDisplay(it.key(), 16)}});
    if (l.reverse_.count(strokes))
      return fail("duplicate_stroke", {{"layout", l.id_}, {"char", sanitizeForDisplay(it.key(), 16)}});
    l.reverse_[strokes] = cps[0];
    l.chars_[cps[0]] = std::move(strokes);
  }
  if (j.contains("missing")) {
    if (!j["missing"].is_array()) return fail("bad_missing", {{"layout", l.id_}});
    for (const auto& v : j["missing"]) {
      std::u32string cps;
      int bad = 0;
      if (!v.is_string() || !decodeUtf8(v.get<std::string>(), cps, bad) || cps.size() != 1 || l.chars_.count(cps[0]))
        return fail("bad_missing", {{"layout", l.id_}});
      l.missing_.push_back(cps[0]);
    }
  }
  return l;
}

std::string Layout::name(const std::string& locale) const {
  auto it = names_.find(locale);
  return it != names_.end() ? it->second : names_.at("en-US");
}

std::string Layout::hosts(const std::string& locale) const {
  auto it = hosts_.find(locale);
  if (it != hosts_.end()) return it->second;
  it = hosts_.find("en-US");
  return it != hosts_.end() ? it->second : "";
}

const std::vector<Stroke>* Layout::find(char32_t c) const {
  auto it = chars_.find(c);
  return it == chars_.end() ? nullptr : &it->second;
}

bool Layout::declaredMissing(char32_t c) const {
  return std::find(missing_.begin(), missing_.end(), c) != missing_.end();
}

std::optional<char32_t> Layout::charFor(const std::vector<Stroke>& strokes) const {
  auto it = reverse_.find(strokes);
  if (it == reverse_.end()) return std::nullopt;
  return it->second;
}

bool Layout::startsSequence(const Stroke& s) const {
  for (const auto& kv : reverse_)
    if (kv.first.size() > 1 && kv.first.front() == s) return true;
  return false;
}

std::vector<Layout> loadLayouts(const std::string& dir, std::vector<Message>* errors) {
  std::vector<Layout> out;
  std::error_code ec;
  std::vector<std::filesystem::path> files;
  for (const auto& e : std::filesystem::directory_iterator(dir, ec))
    if (e.path().extension() == ".json") files.push_back(e.path());
  std::sort(files.begin(), files.end());
  for (const auto& f : files) {
    std::ifstream in(f, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    auto r = Layout::parse(ss.str());
    if (r) out.push_back(std::move(r.value()));
    else if (errors) errors->push_back(r.error());
  }
  std::sort(out.begin(), out.end(), [](const Layout& a, const Layout& b) { return a.id() < b.id(); });
  return out;
}

}  // namespace faina::script
