// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/script_studio.hpp"

#include <sys/stat.h>

#include <algorithm>
#include <nlohmann/json.hpp>

#include "faina/app/storage.hpp"
#include "faina/text.hpp"

namespace faina::app {

namespace {

std::string pick(const std::map<std::string, std::string>& m, const std::string& locale) {
  auto it = m.find(locale);
  if (it != m.end()) return it->second;
  it = m.find("en-US");
  return it != m.end() ? it->second : "";
}

bool hasScriptExtension(const std::string& name) {
  auto ends = [&](const char* ext) {
    std::string e(ext);
    return name.size() > e.size() && toLowerAscii(name.substr(name.size() - e.size())) == e;
  };
  return ends(".txt") || ends(".ducky");
}

bool safeId(const std::string& s) {
  if (s.empty() || s.size() > 48) return false;
  for (char c : s)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
  return true;
}

}  // namespace

std::string ScriptEntry::titleIn(const std::string& locale) const { return builtIn ? pick(title, locale) : id; }
std::string ScriptEntry::descriptionIn(const std::string& locale) const { return pick(description, locale); }

std::string scriptsDir(const std::string& dataDir) { return joinPath(dataDir, "scripts"); }

std::vector<ScriptEntry> builtInScripts(const std::string& resourcesDir) {
  std::vector<ScriptEntry> out;
  std::string dir = joinPath(resourcesDir, "scripts");
  auto text = readFile(joinPath(dir, "scripts.json"), 256 * 1024);
  if (!text) return out;
  auto j = nlohmann::json::parse(*text, nullptr, false);
  if (!j.is_array()) return out;
  for (const auto& e : j) {
    if (!e.is_object() || !e.value("id", nlohmann::json()).is_string() || !e.value("file", nlohmann::json()).is_string())
      continue;
    ScriptEntry s;
    s.id = e["id"].get<std::string>();
    std::string file = e["file"].get<std::string>();
    if (!safeId(s.id) || !hasScriptExtension(file) || file.find('/') != std::string::npos) continue;
    s.path = joinPath(dir, file);
    s.builtIn = true;
    if (e.contains("layout") && e["layout"].is_string()) s.layout = e["layout"].get<std::string>();
    if (e.contains("lesson") && e["lesson"].is_string()) s.lesson = e["lesson"].get<std::string>();
    for (const char* f : {"title", "description"}) {
      if (!e.contains(f) || !e[f].is_object()) continue;
      for (auto it = e[f].begin(); it != e[f].end(); ++it)
        if (it.value().is_string()) (std::string(f) == "title" ? s.title : s.description)[it.key()] = it.value().get<std::string>();
    }
    out.push_back(std::move(s));
  }
  return out;
}

std::vector<ScriptEntry> personalScripts(const std::string& dataDir) {
  std::vector<ScriptEntry> out;
  std::string dir = scriptsDir(dataDir);
  for (const auto& name : listFiles(dir)) {
    if (!hasScriptExtension(name) || cleanScriptName(name) != name) continue;
    ScriptEntry s;
    s.id = name;
    s.path = joinPath(dir, name);
    out.push_back(std::move(s));
  }
  return out;
}

std::string cleanScriptName(const std::string& wanted) {
  std::string n = trim(wanted);
  if (n.empty()) return "";
  for (char c : n)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' ||
          c == '_' || c == '.' || c == '(' || c == ')'))
      return "";
  if (n.front() == '.' || n.find("..") != std::string::npos) return "";
  if (!hasScriptExtension(n)) n += ".txt";
  if (n.size() > 48) return "";
  return n;
}

std::string uniqueScriptName(const std::string& dataDir, const std::string& wanted) {
  std::string base = cleanScriptName(wanted);
  if (base.empty()) base = "untitled.txt";
  auto dot = base.rfind('.');
  std::string stem = base.substr(0, dot), ext = base.substr(dot);
  auto files = listFiles(scriptsDir(dataDir));
  auto taken = [&](const std::string& n) {
    for (const auto& f : files)
      if (toLowerAscii(f) == toLowerAscii(n)) return true;
    return false;
  };
  if (!taken(base)) return base;
  for (int i = 2; i < 1000; ++i) {
    std::string suffix = " (" + std::to_string(i) + ")";
    std::string s = stem.substr(0, std::min(stem.size(), 48 - ext.size() - suffix.size())) + suffix + ext;
    if (!taken(s)) return s;
  }
  return "";
}

Result<std::string> readScript(const std::string& path, const script::Limits& limits) {
  struct stat st {};
  if (::stat(path.c_str(), &st) != 0) return Result<std::string>::fail("studio.error.unreadable");
  if (!S_ISREG(st.st_mode)) return Result<std::string>::fail("studio.error.unreadable");
  if (static_cast<std::uint64_t>(st.st_size) > limits.maxBytes)
    return Result<std::string>::fail("studio.error.too_big", {{"max_kib", std::to_string(limits.maxBytes / 1024)}});
  auto text = readFile(path, limits.maxBytes);
  if (!text) return Result<std::string>::fail("studio.error.unreadable");
  return *text;
}

bool saveScript(const std::string& dataDir, const std::string& name, const std::string& text) {
  if (cleanScriptName(name) != name) return false;
  return writeFileAtomic(joinPath(scriptsDir(dataDir), name), text);
}

bool deleteScript(const std::string& dataDir, const std::string& name) {
  if (cleanScriptName(name) != name) return false;
  removeWithSiblings(joinPath(scriptsDir(dataDir), name));
  struct stat st {};
  return ::stat(joinPath(scriptsDir(dataDir), name).c_str(), &st) != 0;
}

ScriptDoc::ScriptDoc(const std::string& text) {
  std::size_t pos = 0;
  while (pos < text.size() && lines_.size() < limits_.maxLines) {
    auto nl = text.find('\n', pos);
    std::string l = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
    if (!l.empty() && l.back() == '\r') l.pop_back();
    lines_.push_back(std::move(l));
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }
}

std::string ScriptDoc::text() const {
  std::string out;
  for (const auto& l : lines_) out += l + "\n";
  return out;
}

void ScriptDoc::snapshot() {
  undo_.push_back(lines_);
  if (undo_.size() > kUndoDepth) undo_.erase(undo_.begin());
  redo_.clear();
  dirty_ = true;
}

bool ScriptDoc::lineOk(const std::string& l) const {
  return l.size() <= limits_.maxLineBytes && l.find('\n') == std::string::npos && l.find('\r') == std::string::npos;
}

bool ScriptDoc::insert(std::size_t at, const std::string& line) {
  if (at > lines_.size() || lines_.size() >= limits_.maxLines || !lineOk(line)) return false;
  snapshot();
  lines_.insert(lines_.begin() + static_cast<long>(at), line);
  return true;
}

bool ScriptDoc::replace(std::size_t i, const std::string& line) {
  if (i >= lines_.size() || !lineOk(line) || lines_[i] == line) return false;
  snapshot();
  lines_[i] = line;
  return true;
}

bool ScriptDoc::duplicate(std::size_t i) {
  if (i >= lines_.size()) return false;
  return insert(i + 1, std::string(lines_[i]));
}

bool ScriptDoc::remove(std::size_t i) {
  if (i >= lines_.size()) return false;
  snapshot();
  lines_.erase(lines_.begin() + static_cast<long>(i));
  return true;
}

bool ScriptDoc::moveUp(std::size_t i) {
  if (i == 0 || i >= lines_.size()) return false;
  snapshot();
  std::swap(lines_[i - 1], lines_[i]);
  return true;
}

bool ScriptDoc::moveDown(std::size_t i) {
  if (i + 1 >= lines_.size()) return false;
  snapshot();
  std::swap(lines_[i], lines_[i + 1]);
  return true;
}

bool ScriptDoc::undo() {
  if (undo_.empty()) return false;
  redo_.push_back(lines_);
  lines_ = undo_.back();
  undo_.pop_back();
  dirty_ = true;
  return true;
}

bool ScriptDoc::redo() {
  if (redo_.empty()) return false;
  undo_.push_back(lines_);
  lines_ = redo_.back();
  redo_.pop_back();
  dirty_ = true;
  return true;
}

std::optional<std::size_t> ScriptDoc::find(const std::string& needle, std::size_t from) const {
  std::string n = toLowerAscii(needle);
  if (n.empty() || lines_.empty()) return std::nullopt;
  for (std::size_t k = 0; k < lines_.size(); ++k) {
    std::size_t i = (from + k) % lines_.size();
    if (toLowerAscii(lines_[i]).find(n) != std::string::npos) return i;
  }
  return std::nullopt;
}

std::string lineKind(const std::string& line) {
  std::string t = trim(line);
  if (t.empty()) return "empty";
  if (t[0] == '#' || t.rfind("//", 0) == 0) return "comment";
  std::string kw = toLowerAscii(t.substr(0, t.find_first_of(" \t")));
  if (kw == "rem") return "comment";
  if (kw == "type" || kw == "typeln" || kw == "string" || kw == "stringln") return "text";
  if (kw == "press") return "key";
  if (kw == "wait" || kw == "delay") return "wait";
  if (kw == "key_wait" || kw == "line_wait" || kw == "default_delay" || kw == "defaultdelay") return "setting";
  if (kw == "repeat") return "repeat";
  if (script::modifierBit(kw) || script::namedKeyUsage(kw)) return "key";
  return "unknown";
}

bool isSafeLab(const ScriptEntry& entry, const script::Script& parsed, const SafeLabLimits& lim) {
  return entry.builtIn && parsed.ok() && parsed.stats.lines <= lim.maxLines && parsed.stats.estimatedMs <= lim.maxDurationMs;
}

}  // namespace faina::app
