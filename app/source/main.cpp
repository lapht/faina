// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal Faina .nro: links the engine, shows the version and a self-test.
// The real interface (borealis) comes later. Text comes from romfs:/i18n.
#include <switch.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "faina/i18n.hpp"
#include "faina/toolbox.hpp"
#include "faina/version.hpp"
#include "platform_switch.hpp"

namespace {

std::string systemLocale() {
  std::string out = "en-US";
  if (R_SUCCEEDED(setInitialize())) {
    u64 code = 0;
    if (R_SUCCEEDED(setGetSystemLanguage(&code))) {
      char buf[9] = {};
      std::memcpy(buf, &code, sizeof code);  // LanguageCode is a packed string, e.g. "it" or "en-US"
      out = buf;
    }
    setExit();
  }
  return out;
}

}  // namespace

int main(int, char**) {
  consoleInit(nullptr);
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  PadState pad;
  padInitializeDefault(&pad);
  romfsInit();

  faina::SwitchPlatform platform;
  faina::i18n::Catalog cat;
  std::string locale = faina::i18n::resolveLocale(systemLocale(), {"en-US", "it"});
  cat.load("romfs:/i18n", locale);

  auto selfTest = faina::toolbox::hash("sha256", "faina");
  std::printf("%s\n", cat.tr("app.title", {{"version", faina::version()}}).c_str());
  std::printf("%s\n\n", cat.tr("common.tagline").c_str());
  std::printf("%s\n", cat.tr("app.status_dev").c_str());
  std::printf("%s\n", cat.tr("app.core_check", {{"result", selfTest ? selfTest.value().substr(0, 16) : "-"}}).c_str());
  std::printf("%s\n", cat.tr("app.platform", {{"platform", platform.name()}}).c_str());
  std::printf("%s\n\n", cat.tr("app.language", {{"locale", locale}}).c_str());
  std::printf("%s\n", cat.tr("common.not_affiliated").c_str());
  std::printf("%s\n", cat.tr("app.exit_hint").c_str());

  while (appletMainLoop()) {
    padUpdate(&pad);
    if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
    consoleUpdate(nullptr);
  }
  romfsExit();
  consoleExit(nullptr);
  return 0;
}
