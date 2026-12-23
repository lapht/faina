// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/app_state.hpp"

namespace faina::ui {

AppContext& ctx() {
  static AppContext c;
  return c;
}

app::Job& job(const std::string& name) {
  auto& j = ctx().jobs[name];
  if (!j) j = std::make_shared<app::Job>();
  return *j;
}

std::string tr(const std::string& key, const Params& params) { return ctx().cat.tr(key, params); }

bool persistSettings() { return app::saveSettings(ctx().dataDir, ctx().settings); }
bool persistProgress() { return app::saveProgress(ctx().dataDir, ctx().progress); }

const std::vector<std::string>& uiLocales() {
  static const std::vector<std::string> l = {"en-US", "it"};
  return l;
}

}  // namespace faina::ui
