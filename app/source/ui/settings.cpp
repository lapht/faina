// SPDX-License-Identifier: GPL-3.0-or-later
// Settings (language, scan pace, delete data) and About (version, commit, CA list date,
// TLS library, launch mode, licenses).
#include "faina/app/settings.hpp"
#include "faina/app/storage.hpp"
#include "faina/tls.hpp"
#include "faina/version.hpp"
#include "ui/app_state.hpp"
#include "ui/screens.hpp"
#include "ui/widgets.hpp"

namespace faina::ui {

namespace {

std::string languageName(const std::string& code) {
  if (code == "it") return "Italiano";
  if (code == "en-US") return "English";
  return tr("app.settings.language_auto", {{"locale", ctx().systemLocale}});
}

class SettingsScreen : public Screen {
 public:
  SettingsScreen() : Screen("settings", tr("app.settings.title")) {}

 protected:
  void build() override {
    auto* box = new brls::Box(brls::Axis::COLUMN);
    box->setPadding(4, size::gutter, 16, size::gutter);
    lang_ = new Row("language", tr("app.settings.language"), languageName(ctx().settings.locale), nullptr, 78);
    lang_->setOnActivate([this] { nextLanguage(); });
    box->addView(lang_);
    pace_ = new Row("scan-start", "", "", nullptr, 78);
    pace_->setOnActivate([this] { nextPace(); });
    box->addView(pace_);
    auto* del = new Row("warning", tr("app.settings.delete"), tr("app.settings.delete_sub"), nullptr, 78);
    del->setOnActivate([] {
      confirm(tr("app.settings.delete"), tr("app.settings.delete_confirm", {{"path", ctx().dataDir}}), tr("hints.delete"), tr("hints.cancel"),
              [] {
                bool ok = app::deleteAppData(ctx().dataDir);
                ctx().progress = app::Progress{};
                std::string locale = ctx().settings.locale;
                ctx().settings = app::Settings{};
                ctx().settings.locale = locale;  // keep the screen readable until restart
                message(tr(ok ? "app.settings.deleted" : "app.settings.delete_failed"));
              });
    });
    box->addView(del);
    auto* lic = new Row("report", tr("app.settings.licenses"), tr("app.settings.licenses_sub"), nullptr, 78);
    lic->setOnActivate([] { pushLicenses(); });
    box->addView(lic);

    auto* about = new Text(tr("app.settings.about"), size::body, col::amber(), Face::ExtraBold);
    about->setMarginTop(16);
    box->addView(about);
    LaunchMode lm = ctx().svc->launch();
    for (const std::string& line :
         {tr("app.settings.version", {{"version", version()}, {"commit", commit()}}), tr("app.settings.ca", {{"date", caBundleDate()}}),
          tr("app.settings.tls", {{"version", tlsLibraryVersion()}}),
          tr("app.settings.platform", {{"platform", ctx().svc->platform().name()}, {"mode", tr("app.mode." + lm.id)}}),
          tr("app.settings.data", {{"path", ctx().dataDir}}), tr("common.not_affiliated")}) {
      auto* t = new Text(line, size::small + 2, col::cream());
      t->setMarginTop(4);
      box->addView(t);
    }
    body_->addView(scroller(box));
    action(brls::BUTTON_A, "A", tr("app.nav.change"), nullptr);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    updatePace();
  }

 private:
  void nextLanguage() {
    static const std::vector<std::string> order = {"auto", "en-US", "it"};
    auto it = std::find(order.begin(), order.end(), ctx().settings.locale);
    ctx().settings.locale = (it == order.end() || it + 1 == order.end()) ? order.front() : *(it + 1);
    persistSettings();
    std::string want = ctx().settings.locale == "auto" ? ctx().systemLocale : ctx().settings.locale;
    ctx().locale = i18n::resolveLocale(want, uiLocales());
    ctx().cat.load(ctx().res + "i18n", ctx().locale);
    lang_->setSubtitle(languageName(ctx().settings.locale));
    message(tr("app.settings.language_restart"));
  }

  void nextPace() {
    static const std::vector<std::string> order = {"gentle", "normal", "fast"};
    auto it = std::find(order.begin(), order.end(), ctx().settings.pace);
    ctx().settings.pace = (it == order.end() || it + 1 == order.end()) ? order.front() : *(it + 1);
    persistSettings();
    updatePace();
  }

  void updatePace() {
    pace_->setTitle(tr("app.settings.pace") + ": " + tr("app.settings.pace_value." + ctx().settings.pace));
    pace_->setSubtitle(tr("app.settings.pace_sub." + ctx().settings.pace));
  }

  Row *lang_ = nullptr, *pace_ = nullptr;
};

class LicensesScreen : public Screen {
 public:
  LicensesScreen() : Screen("report", tr("app.licenses.title")) {}

 protected:
  void build() override {
    auto* box = new brls::Box(brls::Axis::COLUMN);
    box->setPadding(4, size::gutter, 16, size::gutter);
    auto* t = new Text(tr("app.licenses.body"), size::body, col::cream());
    t->setFocusable(true);
    t->setHideHighlight(true);
    box->addView(t);
    if (auto third = app::readFile(ctx().res + "licenses/THIRD_PARTY.md", 64 * 1024)) {
      auto* m = new Text(*third, size::small, col::muted(), Face::Mono);
      m->setMarginTop(20);
      box->addView(m);
    }
    body_->addView(scroller(box));
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
  }
};

}  // namespace

void pushSettings() { brls::Application::pushActivity(new SettingsScreen()); }
void pushLicenses() { brls::Application::pushActivity(new LicensesScreen()); }

}  // namespace faina::ui
