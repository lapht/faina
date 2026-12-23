// SPDX-License-Identifier: GPL-3.0-or-later
// UPnP port map inspector (#25): what the router forwards, to which device, and what
// that does and does not mean. Read-only: nothing is added, changed or deleted.
#include <cstdlib>
#include <mutex>

#include "faina/app/case_log.hpp"
#include "faina/findings.hpp"
#include "faina/text.hpp"
#include "faina/upnp.hpp"
#include "ui/app_state.hpp"
#include "ui/panes.hpp"
#include "ui/screens.hpp"

namespace faina::ui {


namespace {

struct UpnpRun {
  std::mutex mu;
  std::optional<UpnpReport> report;
};
std::shared_ptr<UpnpRun> g_run = std::make_shared<UpnpRun>();
std::optional<UpnpReport> g_last;  // shown again when the screen reopens, until the app closes

std::string mappingTitle(const UpnpMapping& m) {
  return tr("upnp.mapping_title", {{"protocol", m.protocol}, {"external", std::to_string(m.externalPort)},
                                   {"client", m.internalClient}, {"internal", std::to_string(m.internalPort)}});
}

std::string leaseText(const UpnpMapping& m) {
  if (m.leaseSeconds == 0) return tr("upnp.permanent");
  return tr("upnp.lease", {{"minutes", std::to_string((m.leaseSeconds + 59) / 60)}});
}

// The host and service of the last scan behind a mapping, if the scan saw them.
std::string scanLink(const UpnpMapping& m, bool* found) {
  *found = false;
  auto client = Ipv4::parse(m.internalClient);
  if (!ctx().scan || !client) return tr("upnp.link_no_scan");
  auto snap = ctx().scan->snapshot();
  for (const auto& h : snap.hosts) {
    if (h.host.address != *client) continue;
    *found = true;
    std::string name = h.name.empty() ? tr("app.kind." + h.kind) : h.name;
    if (const ServiceInfo* s = h.serviceAt(m.internalPort))
      return tr("upnp.link_service", {{"host", name}, {"service", s->service}, {"product", trim(s->product + " " + s->version)}});
    bool open = false;
    for (const auto& p : h.openPorts) open |= p.port == m.internalPort;
    return tr(open ? "upnp.link_open" : "upnp.link_closed", {{"host", name}, {"port", std::to_string(m.internalPort)}});
  }
  return tr("upnp.link_unknown_host");
}

class UpnpScreen : public PaneScreen {
 public:
  UpnpScreen() : PaneScreen("ports", tr("upnp.title")) {}
  ~UpnpScreen() override { timer_.stop(); }

 protected:
  void build() override {
    buildPanes();
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_X, "X", tr("app.nav.stop"), [] { job("upnp").cancel(); }, false);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    timer_.setCallback([this] { poll(); });
    if (job("upnp").running()) timer_.start(250);
    rebuild(0);
  }

 private:
  void rebuild(std::size_t focus) {
    clearList();
    bool running = job("upnp").running();
    setHeaderNote(running ? tr("upnp.searching") : (g_last ? tr(std::string("upnp.status.") + upnpStatusId(g_last->status) + ".short") : ""));
    addListNote(tr("upnp.read_only"), col::muted());
    addRow(running ? "scan-stop" : "scan-start", running ? tr("upnp.stop") : tr("upnp.start"), tr("upnp.start_sub"),
           [this] { running_() ? job("upnp").cancel() : start(); }, [this] { showAbout(); });
    if (g_last) {
      const UpnpReport& r = *g_last;
      std::string st = upnpStatusId(r.status);
      std::string tone = r.status == UpnpStatus::Listed ? (r.mappings.empty() ? "ok" : "warning") : "info";
      std::string sub = r.status == UpnpStatus::Listed ? tr("upnp.count", {{"count", std::to_string(r.mappings.size())}})
                                                       : tr("upnp.status." + st + ".short");
      if (r.truncated) sub += "  ·  " + tr("upnp.truncated_short");
      addRow(tone, tr("upnp.status." + st + ".title"), sub, nullptr, [this] { showStatus(); });
      if (r.status == UpnpStatus::Listed) {
        if (!r.mappings.empty()) addSection(tr("upnp.section.mappings"));
        for (std::size_t i = 0; i < r.mappings.size(); ++i) {
          const auto& m = r.mappings[i];
          bool risky = false;
          for (const auto& f : r.findings)
            risky |= f.id == "upnp_mapping_sensitive" && paramValue(f.params, "external") == std::to_string(m.externalPort);
          std::string sub2 = (m.description.empty() ? tr("upnp.no_description") : m.description) + "  ·  " + leaseText(m);
          addRow(!m.enabled ? "info" : (risky ? "risk" : "warning"), mappingTitle(m), sub2, nullptr, [this, i] { showMapping(i); });
        }
      }
      addRow("learn", tr("upnp.lesson"), tr("upnp.lesson_sub"), [] { pushLesson("upnp-port-mapping"); },
             [this] { showReachable(); }, 70);
      if (r.status != UpnpStatus::NoGateway)
        addRow("report", tr("upnp.save_case"), tr("upnp.save_case_sub"), [this] { saveToCase(); },
               [this] { showText(tr("upnp.save_case_about")); }, 70);
    }
    focusRow(focus);
  }
  static bool running_() { return job("upnp").running(); }

  void showText(const std::string& t) {
    clearDetail();
    para(t);
  }
  void showAbout() {
    clearDetail();
    detailTitle(tr("upnp.about_title"));
    para(tr("upnp.about"));
    heading(tr("upnp.reachable_title"));
    para(tr("upnp.reachable"), Face::Regular, col::muted());
  }
  void showReachable() {
    clearDetail();
    detailTitle(tr("upnp.reachable_title"));
    para(tr("upnp.reachable"));
  }
  void showStatus() {
    const UpnpReport& r = *g_last;
    std::string st = upnpStatusId(r.status);
    clearDetail();
    detailTitle(tr("upnp.status." + st + ".title"));
    para(tr("upnp.status." + st + ".about"));
    if (!r.detail.id.empty()) para(tr(r.detail), Face::Regular, col::muted());
    if (r.status != UpnpStatus::NoGateway) {
      heading(tr("upnp.router"));
      para(tr("upnp.router_line", {{"address", r.gateway.str()}}));
      if (!r.friendlyName.empty()) para(r.friendlyName);
      if (!r.model.empty()) para(r.model, Face::Regular, col::muted());
      if (!r.serviceType.empty()) para(r.serviceType, Face::Mono, col::muted());
    }
    if (r.status == UpnpStatus::Listed) {
      heading(tr("finding.upnp_mappings_readable.title", {{"count", std::to_string(r.mappings.size())}}));
      para(tr("finding.upnp_mappings_readable.explain", {{"count", std::to_string(r.mappings.size())}}));
      para(tr("finding.upnp_mappings_readable.fix", {{"count", std::to_string(r.mappings.size())}}), Face::Regular, col::muted());
    }
  }
  void showMapping(std::size_t i) {
    const UpnpMapping& m = g_last->mappings[i];
    const Finding* f = nullptr;
    for (const auto& x : g_last->findings)
      if (x.id != "upnp_mappings_readable" && paramValue(x.params, "external") == std::to_string(m.externalPort) &&
          paramValue(x.params, "protocol") == m.protocol)
        f = &x;
    clearDetail();
    detailTitle(mappingTitle(m));
    if (f) chip(severityTone(f->severity));
    para(tr("upnp.mapping_about", {{"protocol", m.protocol}, {"external", std::to_string(m.externalPort)},
                                   {"client", m.internalClient}, {"internal", std::to_string(m.internalPort)}}));
    para(tr("upnp.description", {{"text", m.description.empty() ? tr("upnp.no_description") : m.description}}));
    para(leaseText(m) + (m.enabled ? "" : "  ·  " + tr("upnp.disabled")), Face::Regular, col::muted());
    if (!m.remoteHost.empty()) para(tr("upnp.remote_only", {{"host", m.remoteHost}}), Face::Regular, col::muted());
    heading(tr("upnp.behind"));
    bool found = false;
    para(scanLink(m, &found));
    if (f) {
      heading(tr("app.host.why"));
      para(tr("finding." + f->id + ".explain", f->params));
      heading(tr("app.host.fix"));
      para(tr("finding." + f->id + ".fix", f->params));
    }
    heading(tr("upnp.reachable_title"));
    para(tr("upnp.reachable_short"), Face::Regular, col::muted());
  }

  void start() {
    NetStatus n = ctx().svc->network();
    if (!n.up) {
      message(tr("app.scan.no_network"));
      return;
    }
    UpnpOptions o;
    if (n.gateway.value != 0) o.expectedGateway = n.gateway;
#ifndef __SWITCH__
    // PC only: a fake router on loopback for the screenshots (tools/app_shots.py).
    if (const char* s = std::getenv("FAINA_SSDP_ADDR")) {
      std::string v = s;
      auto colon = v.rfind(':');
      unsigned long port = 0;
      auto a = Ipv4::parse(v.substr(0, colon));
      if (a && colon != std::string::npos && parseUint(v.substr(colon + 1), 65535, port))
        o.ssdp.destination = Endpoint{*a, static_cast<std::uint16_t>(port)};
    }
#endif
    Platform& platform = ctx().svc->platform();
    auto run = g_run;
    {
      std::lock_guard<std::mutex> lock(run->mu);
      run->report.reset();
    }
    job("upnp").start([run, o, &platform](app::Job& j) {
      UpnpReport r = inspectUpnp(platform, o, &j.token(), [&j](const char*, std::size_t d, std::size_t t) { j.setProgress(d, t); });
      std::lock_guard<std::mutex> lock(run->mu);
      run->report = std::move(r);
    });
    timer_.start(250);
    rebuild(0);
  }

  void poll() {
    if (job("upnp").running()) {
      auto p = job("upnp").progress();
      if (p.second > 1) setHeaderNote(tr("upnp.reading", {{"count", std::to_string(p.first)}}));
      return;
    }
    timer_.stop();
    {
      std::lock_guard<std::mutex> lock(g_run->mu);
      if (g_run->report) g_last = std::move(g_run->report);
      g_run->report.reset();
    }
    rebuild(1);
  }

  void saveToCase() {
    UpnpReport r = *g_last;
    saveInspection("upnp", [r](bool reveal) { return upnpJson(r, reveal); }, tr("upnp.title"));
  }

  static app::ojson upnpJson(const UpnpReport& r, bool reveal) {
    app::ojson maps = app::ojson::array();
    for (const auto& m : r.mappings)
      // Descriptions often carry a device or a person's name: masked unless the case keeps values (#28).
      maps.push_back({{"protocol", m.protocol}, {"external_port", m.externalPort}, {"internal_client", m.internalClient},
                      {"internal_port", m.internalPort}, {"enabled", m.enabled}, {"lease_seconds", m.leaseSeconds},
                      {"description", app::maskValue(m.description, reveal)}});
    app::ojson data{{"status", upnpStatusId(r.status)}, {"gateway", r.gateway.str()}, {"model", r.model},
                    {"service_type", r.serviceType}, {"truncated", r.truncated}, {"mappings", maps}};
    if (!r.detail.id.empty()) data["detail"] = r.detail.id;
    return data;
  }

  brls::RepeatingTimer timer_;
};

}  // namespace

void pushUpnp() { brls::Application::pushActivity(new UpnpScreen()); }

}  // namespace faina::ui
