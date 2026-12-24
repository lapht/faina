// SPDX-License-Identifier: GPL-3.0-or-later
#include <iterator>

#include "ui/app_state.hpp"
#include "ui/screens.hpp"
#include "ui/widgets.hpp"

namespace faina::ui {

std::string mascotLine(const std::string& id) { return tr("mascot." + id); }

namespace {

class HomeScreen : public Screen {
 public:
  HomeScreen() : Screen("", "") { hasHeader_ = false; }

  void willAppear(bool resetState) override {
    Screen::willAppear(resetState);
    refresh();
  }

 protected:
  void build() override {
    auto* main = new brls::Box(brls::Axis::ROW);
    main->setGrow(1);

    auto* left = new brls::Box(brls::Axis::COLUMN);
    left->setWidth(640);
    left->setPadding(32, 0, 0, size::gutter);
    auto* name = new Text("faina", 76, col::cream(), Face::ExtraBold);
    left->addView(name);
    auto* tagline = new Text(tr("common.tagline"), size::body, col::amber(), Face::SemiBold);
    tagline->setMarginBottom(18);
    left->addView(tagline);
    auto* b = bubble(mascotLine("idle"), 520);
    b->setMarginBottom(18);
    left->addView(b);
    auto* scene = new Sprite(pictureAtlas(ctx().res + "brand/scenes/rooftops-home.png"), "all", 1);
    left->addView(scene);
    main->addView(left);

    auto* menu = new brls::Box(brls::Axis::COLUMN);
    menu->setGrow(1);
    menu->setPadding(32, size::gutter, 0, 16);
    struct Item {
      const char* icon;
      const char* key;
      void (*open)();
    };
    const Item items[] = {
        {"discover", "scan", [] { startScan(); }},
        {"services", "network", [] { pushNetwork(); }},
        {"report", "cases", [] { pushCases(); }},
        {"toolbox", "toolbox", [] { pushToolbox(); }},
        {"usb", "studio", [] { pushStudio(); }},
        {"learn", "academy", [] { pushAcademy(); }},
        {"ctf", "challenges", [] { pushChallenges(); }},
        {"diagnostics", "diagnostics", [] { pushDiagnostics(); }},
        {"settings", "settings", [] { pushSettings(); }},
    };
    // Tools first, learning after them (the toolbox comes before the game, #56).
    const float rowHeight = std::size(items) > 8 ? 60.f : std::size(items) > 7 ? 64.f : std::size(items) > 6 ? 72.f : 86.f;
    for (const auto& it : items) {
      auto* r = new Row(it.icon, tr(std::string("app.home.") + it.key), tr(std::string("app.home.") + it.key + "_sub"), nullptr, rowHeight);
      auto open = it.open;
      r->setOnActivate([open] { open(); });
      menu->addView(r);
    }
    main->addView(menu);
    body_->addView(main);

    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);  // rows handle A; shown for clarity
    action(brls::BUTTON_START, "+", tr("app.nav.exit"), [] { brls::Application::quit(); });
    root_->registerAction("", brls::BUTTON_B, [](brls::View*) { return true; }, true);  // home: B does nothing
    refresh();
  }
  void resumed() override { refresh(); }  // level and XP after a quiz or a challenge

 private:
  void refresh() {
    if (!hints_) return;
    NetStatus n = ctx().svc->network();
    std::string net = n.up ? tr("app.home.net_ok", {{"address", n.address.str()},
                                                     {"prefix", std::to_string(Cidr::fromAddressMask(n.address, n.netmask).prefix)},
                                                     {"gateway", n.gateway.str()}})
                           : tr("app.home.net_none");
    hints_->setNote(net + "   ·   " + tr("app.home.level", {{"level", std::to_string(ctx().progress.level())},
                                                            {"xp", std::to_string(ctx().progress.xp())}}));
  }
};

}  // namespace

void pushHome() { brls::Application::pushActivity(new HomeScreen()); }

}  // namespace faina::ui
