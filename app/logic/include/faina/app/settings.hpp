// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// User settings, saved as settings.json in the data folder.

#include <optional>
#include <string>

#include "faina/app/storage.hpp"

namespace faina::app {

// Bump when the first-run notice changes enough that users must accept it again.
constexpr int kNoticeVersion = 1;
constexpr int kScriptIntroVersion = 1;

struct Settings {
  int acceptedNotice = 0;      // kNoticeVersion once the user accepted "own networks only"
  std::string locale = "auto"; // "auto" follows the console; else "en-US", "it", ...
  std::string pace = "normal"; // "gentle", "normal", "fast" (pace.hpp)
  // USB Script Studio (0.3): kScriptIntroVersion once the user read the explanation
  // for custom scripts (#23); the layout last chosen for the computer ("" = ask).
  int scriptIntro = 0;
  std::string scriptLayout;
  bool accepted() const { return acceptedNotice >= kNoticeVersion; }
};

std::string settingsToJson(const Settings& s);
// Strict: wrong types or unknown values make the document invalid.
std::optional<Settings> settingsFromJson(const std::string& text);

struct LoadedSettings {
  Settings settings;
  Recovered from = Recovered::None;  // None: defaults (first run or every copy unreadable)
};
LoadedSettings loadSettings(const std::string& dataDir);
bool saveSettings(const std::string& dataDir, const Settings& s);

// Deletes everything Faina wrote in dataDir (settings, progress, reports, diagnostics,
// cases and exports).
// The folder itself stays. Returns false if something could not be removed.
bool deleteAppData(const std::string& dataDir);

}  // namespace faina::app
