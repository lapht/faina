// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/settings.hpp"

#include <nlohmann/json.hpp>

#include "faina/app/pace.hpp"

namespace faina::app {

namespace {
const char* kFile = "settings.json";

bool validLocale(const std::string& l) {
  if (l == "auto") return true;
  if (l.empty() || l.size() > 16) return false;
  for (char c : l)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-')) return false;
  return true;
}
}  // namespace

std::string settingsToJson(const Settings& s) {
  nlohmann::json j;
  j["schema"] = 1;
  j["accepted_notice"] = s.acceptedNotice;
  j["locale"] = s.locale;
  j["pace"] = s.pace;
  if (s.scriptIntro) j["script_intro"] = s.scriptIntro;
  if (!s.scriptLayout.empty()) j["script_layout"] = s.scriptLayout;
  return j.dump(2) + "\n";
}

std::optional<Settings> settingsFromJson(const std::string& text) {
  auto j = nlohmann::json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return std::nullopt;
  if (!j.contains("schema") || !j["schema"].is_number_integer() || j["schema"].get<int>() != 1) return std::nullopt;
  Settings s;
  if (j.contains("accepted_notice")) {
    if (!j["accepted_notice"].is_number_integer()) return std::nullopt;
    s.acceptedNotice = j["accepted_notice"].get<int>();
  }
  if (j.contains("locale")) {
    if (!j["locale"].is_string() || !validLocale(j["locale"].get<std::string>())) return std::nullopt;
    s.locale = j["locale"].get<std::string>();
  }
  if (j.contains("pace")) {
    if (!j["pace"].is_string() || !paceFromId(j["pace"].get<std::string>())) return std::nullopt;
    s.pace = j["pace"].get<std::string>();
  }
  if (j.contains("script_intro")) {
    if (!j["script_intro"].is_number_integer()) return std::nullopt;
    s.scriptIntro = j["script_intro"].get<int>();
  }
  if (j.contains("script_layout")) {
    if (!j["script_layout"].is_string() || !validLocale(j["script_layout"].get<std::string>())) return std::nullopt;
    s.scriptLayout = j["script_layout"].get<std::string>();
  }
  return s;
}

LoadedSettings loadSettings(const std::string& dataDir) {
  LoadedSettings out;
  auto text = readWithRecovery(joinPath(dataDir, kFile), [](const std::string& t) { return settingsFromJson(t).has_value(); },
                               &out.from);
  if (text) out.settings = *settingsFromJson(*text);
  return out;
}

bool saveSettings(const std::string& dataDir, const Settings& s) {
  return writeFileAtomic(joinPath(dataDir, kFile), settingsToJson(s));
}

bool deleteAppData(const std::string& dataDir) {
  removeWithSiblings(joinPath(dataDir, kFile));
  removeWithSiblings(joinPath(dataDir, "progress.json"));
  bool ok = removeTree(joinPath(dataDir, "reports"));
  ok = removeTree(joinPath(dataDir, "diagnostics")) && ok;
  // 0.2: cases and their exports (#29); the network tools keep their state in cases/.
  ok = removeTree(joinPath(dataDir, "cases")) && ok;
  ok = removeTree(joinPath(dataDir, "exports")) && ok;
  removeWithSiblings(joinPath(dataDir, "guest-test.json"));  // #26
  ok = removeTree(joinPath(dataDir, "scripts")) && ok;        // 0.3 personal scripts
  return ok;
}

}  // namespace faina::app
