// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// State shared by the screens: services, translations, settings, progress, the scan.

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "faina/app/diagnostics.hpp"
#include "faina/app/job.hpp"
#include "faina/app/progress.hpp"
#include "faina/app/scan_session.hpp"
#include "faina/app/script_runner.hpp"
#include "faina/app/settings.hpp"
#include "faina/i18n.hpp"
#include "services.hpp"

namespace faina::ui {

struct AppContext {
  Services* svc = nullptr;
  i18n::Catalog cat;
  std::string locale = "en-US";        // resolved
  std::string systemLocale = "en-US";  // as reported by the console
  std::string res;                     // resources folder ("romfs:/")
  std::string dataDir;
  app::Settings settings;
  app::Progress progress;
  std::unique_ptr<app::ScanSession> scan;
  app::ScanConfig scanConfig;
  bool diagnosticRunning = false;
  std::map<std::string, app::DiagResult> diagResults;  // last result of each test, until the app closes
  std::string clipboard;  // a tool result copied inside Faina, until the app closes (#69)
  std::vector<std::string> startupNotes;  // translated messages to show once (recovered files)
  // Network tools of 0.2: one background job each, alive until the app closes, so
  // leaving a screen never waits for the network.
  std::map<std::string, std::shared_ptr<app::Job>> jobs;
  // USB Studio (0.3): the keyboard device and its runner thread, created when the
  // studio first needs them; scripts simulated to the end in this session, by
  // "<hash>/<layout>" (a run needs one, #23).
  std::unique_ptr<app::KeyboardDevice> usbDevice;
  std::unique_ptr<app::ScriptRunner> runner;
  std::set<std::string> simulated;
};

app::Job& job(const std::string& name);
app::ScriptRunner& studioRunner();

AppContext& ctx();
std::string tr(const std::string& key, const Params& params = {});
inline std::string tr(const Message& m) { return tr(m.id, m.params); }
// Why a TLS service of the scan has no certificate, translated; "" when it has one (#93).
std::string certificateMissing(const TlsTargetReport& t);
bool persistSettings();
bool persistProgress();
// Available UI languages (resources/i18n folders the app ships).
const std::vector<std::string>& uiLocales();

}  // namespace faina::ui
