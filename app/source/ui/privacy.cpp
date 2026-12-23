// SPDX-License-Identifier: GPL-3.0-or-later
// "What your devices reveal" (#28): what devices announce about themselves with mDNS and
// SSDP, sorted by category. Values are shown here and masked when saved (unless the
// case keeps them).
#include <cstdlib>
#include <mutex>

#include "faina/app/case_log.hpp"
#include "faina/privacy.hpp"
#include "faina/text.hpp"
#include "ui/app_state.hpp"
#include "ui/panes.hpp"
#include "ui/screens.hpp"

namespace faina::ui {

namespace {

struct PrivacyRun {
  std::mutex mu;
  std::optional<PrivacyReport> report;
  Message error;
};
std::shared_ptr<PrivacyRun> g_run = std::make_shared<PrivacyRun>();
std::optional<PrivacyReport> g_last;
Message g_lastError;

std::optional<Endpoint> envEndpoint(const char* name) {
#ifndef __SWITCH__
  // PC only: fake responders on loopback for the screenshots (tools/app_shots.py).
  if (const char* s = std::getenv(name)) {
    std::string v = s;
    auto colon = v.rfind(':');
    unsigned long port = 0;
    auto a = Ipv4::parse(v.substr(0, colon));
    if (a && colon != std::string::npos && parseUint(v.substr(colon + 1), 65535, port))
      return Endpoint{*a, static_cast<std::uint16_t>(port)};
  }
#else
  (void)name;
#endif
  return std::nullopt;
}

std::string deviceTitle(const PrivacyDevice& d) { return d.label.empty() ? d.address.str() : d.label; }

std::string deviceSub(const PrivacyDevice& d) {
  std::string s = d.address.str();
  for (const auto& c : privacyCategories())
    if (std::size_t n = d.count(c)) s += "  ·  " + tr("privacy.count." + c, {{"count", std::to_string(n)}});
  return s;
}

std::string deviceTone(const PrivacyDevice& d) {
  if (d.count("personal_name") || d.count("unique_id")) return "warning";
  return d.revealed.empty() ? "ok" : "info";
}

class PrivacyScreen : public PaneScreen {
 public:
  PrivacyScreen() : PaneScreen("services", tr("privacy.title")) {}
  ~PrivacyScreen() override { timer_.stop(); }

 protected:
  void build() override {
    buildPanes();
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_X, "X", tr("app.nav.stop"), [] { job("privacy").cancel(); }, false);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    timer_.setCallback([this] { poll(); });
    if (job("privacy").running()) timer_.start(250);
    rebuild(0);
  }

 private:
  void rebuild(std::size_t focus) {
    clearList();
    bool running = job("privacy").running();
    setHeaderNote(running ? tr("privacy.listening")
                          : (g_last ? tr("privacy.devices", {{"count", std::to_string(g_last->devices.size())}}) : ""));
    addListNote(tr("privacy.local_only"), col::muted());
    addRow(running ? "scan-stop" : "scan-start", running ? tr("privacy.stop") : tr("privacy.start"), tr("privacy.start_sub"),
           [this] { job("privacy").running() ? job("privacy").cancel() : start(); }, [this] { showAbout(); });
    if (!g_lastError.id.empty()) addListNote(tr(g_lastError), col::coral());
    if (g_last) {
      for (const auto& n : g_last->notes) addListNote(tr(n), col::muted());
      if (g_last->devices.empty())
        addRow("ok", tr("privacy.nothing"), tr("privacy.nothing_sub"), nullptr, [this] { showText(tr("privacy.nothing_about")); });
      for (std::size_t i = 0; i < g_last->devices.size(); ++i)
        addRow(deviceTone(g_last->devices[i]), deviceTitle(g_last->devices[i]), deviceSub(g_last->devices[i]), nullptr,
               [this, i] { showDevice(i); });
      addRow("learn", tr("privacy.lesson"), tr("privacy.lesson_sub"), [] { pushLesson("what-devices-reveal"); },
             [this] { showAbout(); }, 70);
      if (!g_last->devices.empty())
        addRow("report", tr("privacy.save_case"), tr("privacy.save_case_sub"), [this] { saveToCase(); },
               [this] { showText(tr("privacy.save_case_about")); }, 70);
    }
    focusRow(focus);
  }

  void showText(const std::string& t) {
    clearDetail();
    para(t);
  }
  void showAbout() {
    clearDetail();
    detailTitle(tr("privacy.about_title"));
    para(tr("privacy.about"));
    heading(tr("privacy.who_title"));
    para(tr("privacy.who"), Face::Regular, col::muted());
  }

  void showDevice(std::size_t i) {
    const PrivacyDevice& d = g_last->devices[i];
    clearDetail();
    detailTitle(deviceTitle(d));
    para(d.address.str(), Face::Regular, col::muted());
    if (d.revealed.empty()) para(tr("privacy.device_nothing"));
    for (const auto& c : privacyCategories()) {
      if (!d.count(c)) continue;
      heading(tr("privacy.category." + c + ".title"));
      std::size_t shown = 0;
      for (const auto& r : d.revealed) {
        if (r.category != c) continue;
        if (++shown > 12) {
          para(tr("case.and_more", {{"count", std::to_string(d.count(c) - 12)}}), Face::Regular, col::muted());
          break;
        }
        std::string where = tr("privacy.where." + r.item.where) + (r.item.key.empty() ? "" : " \"" + r.item.key + "\"");
        para(r.item.value, Face::Mono);
        para(where + "  ·  " + tr("privacy.uncertainty." + r.uncertainty), Face::Regular, col::muted());
      }
      para(tr("privacy.category." + c + ".reduce"), Face::Regular, col::amber());
    }
    heading(tr("privacy.who_title"));
    para(tr("privacy.who"), Face::Regular, col::muted());
  }

  void start() {
    NetStatus n = ctx().svc->network();
    if (!n.up) {
      message(tr("app.scan.no_network"));
      return;
    }
    auto rules = loadPrivacyRules(ctx().res + "privacy/rules.json");
    if (!rules) {
      message(tr(rules.error()));
      return;
    }
    PrivacyOptions o;
    o.network = Cidr::fromAddressMask(n.address, n.netmask);
    if (auto e = envEndpoint("FAINA_MDNS_ADDR")) {
      o.mdns.destination = *e;
      o.network.reset();
    }
    if (auto e = envEndpoint("FAINA_SSDP_ADDR")) {
      o.ssdp.destination = *e;
      o.network.reset();
    }
    // One question at a time: one socket, which suits the few BSD sessions of applet mode.
    Platform& platform = ctx().svc->platform();
    auto run = g_run;
    {
      std::lock_guard<std::mutex> lock(run->mu);
      run->report.reset();
    }
    std::vector<PrivacyRule> rs = rules.value();
    job("privacy").start([run, rs, o, &platform](app::Job& j) {
      PrivacyReport r = inspectPrivacy(platform, rs, o, &j.token(), [&j](const char*, std::size_t d, std::size_t t) { j.setProgress(d, t); });
      std::lock_guard<std::mutex> lock(run->mu);
      run->report = std::move(r);
    });
    g_lastError = {};
    timer_.start(250);
    rebuild(0);
  }

  void poll() {
    if (job("privacy").running()) return;
    timer_.stop();
    {
      std::lock_guard<std::mutex> lock(g_run->mu);
      if (g_run->report) g_last = std::move(g_run->report);
      g_run->report.reset();
    }
    rebuild(1);
  }

  void saveToCase() {
    PrivacyReport r = *g_last;
    saveInspection(
        "privacy",
        [r](bool reveal) {
          app::ojson devs = app::ojson::array();
          for (const auto& d : r.devices) {
            app::ojson items = app::ojson::array();
            for (const auto& x : d.revealed)
              items.push_back({{"category", x.category}, {"where", x.item.where}, {"key", x.item.key},
                               {"value", app::maskValue(x.item.value, reveal)}, {"rule", x.ruleId}, {"uncertainty", x.uncertainty}});
            devs.push_back({{"address", d.address.str()}, {"label", app::maskValue(d.label, reveal)}, {"items", items}});
          }
          return app::ojson{{"devices", devs}, {"service_types", r.serviceTypes}, {"descriptions", r.descriptions}};
        },
        tr("privacy.title"));
  }

  brls::RepeatingTimer timer_;
};

}  // namespace

void pushPrivacy() { brls::Application::pushActivity(new PrivacyScreen()); }

}  // namespace faina::ui
