// SPDX-License-Identifier: GPL-3.0-or-later
// "Your network" (0.2): the tools that answer questions about the home network.
#include "ui/app_state.hpp"
#include "ui/panes.hpp"
#include "ui/screens.hpp"

namespace faina::ui {

namespace {

struct Tool {
  const char* id;    // net.tool.<id>
  const char* icon;
  void (*open)();
};

const std::vector<Tool>& tools() {
  static const std::vector<Tool> t = {
      {"upnp", "ports", [] { pushUpnp(); }},
      {"privacy", "services", [] { pushPrivacy(); }},
      {"dns", "web", [] { pushDns(); }},
      {"guest", "compare", [] { pushGuest(); }},
      {"trust", "tls", [] { pushTrust(); }},
  };
  return t;
}

class NetworkScreen : public PaneScreen {
 public:
  NetworkScreen() : PaneScreen("discover", tr("net.title")) {}

 protected:
  void build() override {
    buildPanes();
    addListNote(tr("net.intro"), col::muted());
    for (const auto& t : tools()) {
      std::string id = t.id;
      auto open = t.open;
      addRow(t.icon, tr("net.tool." + id + ".title"), tr("net.tool." + id + ".sub"), [open] { open(); },
             [this, id] {
               clearDetail();
               detailTitle(tr("net.tool." + id + ".title"));
               para(tr("net.tool." + id + ".about"));
               heading(tr("net.learn"));
               para(tr("net.tool." + id + ".learn"), Face::Regular, col::muted());
             });
    }
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    focusRow(0);
  }
};

}  // namespace

void pushNetwork() { brls::Application::pushActivity(new NetworkScreen()); }

}  // namespace faina::ui
