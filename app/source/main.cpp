// SPDX-License-Identifier: GPL-3.0-or-later
// Faina app entry point (Switch .nro and PC desktop program, same interface).
// On Switch, sockets, romfs and system services are initialised before main() by
// borealis' switch_wrapper.c (userAppInit): never initialise them a second time.
#include <unistd.h>

#include <borealis.hpp>
#include <cstdlib>

#include "faina/app/settings.hpp"
#include "faina/app/storage.hpp"
#include "ui/app_state.hpp"
#include "ui/screens.hpp"
#include "ui/widgets.hpp"

namespace faina::ui {
void startScreenshotTour();  // shots.cpp (PC only)
}

int main(int argc, char* argv[]) {
  using namespace faina;
  using namespace faina::ui;
  for (int i = 1; i < argc; i++)
    if (std::string(argv[i]) == "-d") brls::Logger::setLogLevel(brls::LogLevel::LOG_DEBUG);

  AppContext& c = ctx();
  c.svc = &services();
  c.res = c.svc->resourcesDir();
  c.dataDir = c.svc->dataDir();
  app::ensureDir(c.dataDir);

  auto ls = app::loadSettings(c.dataDir);
  c.settings = ls.settings;
  auto lp = app::loadProgress(c.dataDir);
  c.progress = lp.progress;
  c.systemLocale = c.svc->systemLocale();
  std::string want = c.settings.locale == "auto" ? c.systemLocale : c.settings.locale;
  c.locale = i18n::resolveLocale(want, uiLocales());
  c.cat.load(c.res + "i18n", c.locale);

  auto noteRecovery = [&](app::Recovered from, const std::string& file) {
    std::string p = app::joinPath(c.dataDir, file);
    bool existed = ::access(p.c_str(), F_OK) == 0 || ::access((p + ".bak").c_str(), F_OK) == 0 ||
                   ::access((p + ".tmp").c_str(), F_OK) == 0;
    if (from == app::Recovered::Backup || from == app::Recovered::Temp)
      c.startupNotes.push_back(tr("app.settings.recovered", {{"file", file}}));
    else if (from == app::Recovered::None && existed)
      c.startupNotes.push_back(tr("app.settings.reset_defaults", {{"file", file}}));
  };
  noteRecovery(ls.from, "settings.json");
  noteRecovery(lp.from, "progress.json");

  // borealis: same language for its own hints, our fonts, no Nintendo font files.
  brls::Platform::APP_LOCALE_DEFAULT = c.locale;
  brls::FontLoader::USER_FONT_PATH = c.res + "brand/fonts/SofiaSans-Regular.ttf";
  brls::FontLoader::USER_ICON_PATH = c.res + "brand/fonts/none.ttf";  // no icon font is shipped
  if (!brls::Application::init()) {
    brls::Logger::error("Unable to init borealis");
    return EXIT_FAILURE;
  }
  brls::Application::createWindow("Faina");
  brls::Application::getPlatform()->setThemeVariant(brls::ThemeVariant::DARK);
  brls::Application::setGlobalQuit(false);
  loadFonts(c.res);
  loadAtlases(c.res);

  // Sleep invalidates sockets: stop a running scan, it can be started again.
  c.svc->setResumeHandler([] {
    if (ctx().scan && ctx().scan->running()) ctx().scan->stop(app::ScanSession::StopReason::Suspended);
    if (ctx().runner) ctx().runner->stop(script::StopReason::Sleep);  // a run never goes on after sleep
  });

  pushRoot();
  if (c.settings.accepted()) pushHome();
  else pushNotice();
  for (const auto& n : c.startupNotes) message(n);

#ifndef __SWITCH__
  if (std::getenv("FAINA_SHOTS")) startScreenshotTour();
#endif

  while (brls::Application::mainLoop()) {
  }
  c.scan.reset();  // stops and joins the worker before the process exits
  // USB Studio: stops a run (all keys released), closes usb:ds, joins the thread.
  c.runner.reset();
  c.usbDevice.reset();
  return EXIT_SUCCESS;
}
