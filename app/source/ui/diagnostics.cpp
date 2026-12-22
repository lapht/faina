// SPDX-License-Identifier: GPL-3.0-or-later
// Diagnostics: one test at a time, started by hand, explained before it runs.
#include <atomic>
#include <ctime>
#include <memory>

#include "faina/app/diagnostics.hpp"
#include "faina/app/storage.hpp"
#include "faina/app/thread.hpp"
#include "faina/discovery.hpp"
#include "faina/text.hpp"
#include "faina/tls.hpp"
#include "faina/version.hpp"
#include "ui/app_state.hpp"
#include "ui/screens.hpp"
#include "ui/widgets.hpp"

namespace faina::ui {

namespace {

std::string iconFor(const std::string& id) {
  static const std::map<std::string, std::string> m = {
      {"network", "discover"}, {"tcp", "ports"},      {"ping", "scan-start"}, {"multicast", "services"}, {"tls", "tls"},
      {"raw", "diagnostics"},  {"nfc", "nfc"},        {"bluetooth", "bluetooth"}, {"usb", "usb"},      {"system", "info"}};
  auto it = m.find(id);
  return it == m.end() ? "info" : it->second;
}

NVGcolor statusColor(app::DiagStatus s) {
  switch (s) {
    case app::DiagStatus::Passed: return col::mint();
    case app::DiagStatus::Failed: return col::coral();
    case app::DiagStatus::Inconclusive:
    case app::DiagStatus::Running: return col::amber();
    default: return col::muted();
  }
}

// Lines keep stable ids as parameters (the saved report does not depend on the
// language); the launch mode is translated only for display (#66).
std::string lineText(Message l) {
  for (auto& p : l.params)
    if (p.first == "mode" && (p.second == "application" || p.second == "applet" || p.second == "pc"))
      p.second = tr("app.mode." + p.second);
  return tr(l);
}

bool needsConfirmation(const std::string& id) { return id == "raw" || id == "bluetooth" || id == "usb" || id == "nfc"; }

class DiagnosticsScreen : public Screen {
 public:
  DiagnosticsScreen() : Screen("diagnostics", tr("app.diag.title")), alive_(std::make_shared<std::atomic<bool>>(true)) {
    NetStatus n = ctx().svc->network();
    Ipv4 t = n.gateway.value ? n.gateway : n.address;
    tcpTarget_ = t.str();
    tlsTarget_ = t.str() + ":443";
  }
  ~DiagnosticsScreen() override {
    *alive_ = false;
    cancel_->cancel();
    worker_.join();
    ctx().diagnosticRunning = false;
  }

 protected:
  void build() override {
    setHeaderNote(tr("app.diag.privacy"));
    auto* main = new brls::Box(brls::Axis::ROW);
    main->setGrow(1);
    main->setShrink(1);
    auto* list = new brls::Box(brls::Axis::COLUMN);
    list->setPadding(4, 16, 8, size::gutter);
    for (const auto& id : app::diagnosticIds()) {
      auto* r = new Row(iconFor(id), tr("diag.test." + id + ".title"), "", nullptr, 66);
      r->setOnFocus([this, id] {
        current_ = id;
        showDetail();
      });
      r->setOnActivate([this, id] { requestRun(id); });
      list->addView(r);
      rows_[id] = r;
      updateRow(id);
    }
    auto* left = scroller(list);
    left->setWidth(560);
    left->setGrow(0);
    main->addView(left);
    detail_ = new brls::Box(brls::Axis::COLUMN);
    detail_->setPadding(4, size::gutter, 16, 24);
    main->addView(scroller(detail_));
    body_->addView(main);
    action(brls::BUTTON_A, "A", tr("app.nav.run"), nullptr);
    action(brls::BUTTON_X, "X", tr("app.diag.set_target"), [this] { editTarget(); });
    action(brls::BUTTON_Y, "Y", tr("app.nav.save_report"), [this] { save(); });
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] {
      cancel_->cancel();
      back();
    });
    current_ = app::diagnosticIds().front();
    showDetail();
  }

 private:
  std::string logPath() const { return app::joinPath(ctx().dataDir, "diagnostics/log.txt"); }

  void updateRow(const std::string& id) {
    const app::DiagResult& r = results_[id];
    // In a night chip, so it stays readable on the amber (selected) row.
    auto* chip = new brls::Box(brls::Axis::ROW);
    chip->setPadding(4, 10, 4, 10);
    chip->setBackgroundColor(col::night());
    auto* t = new Text(tr(std::string("diag.status.") + app::diagStatusId(r.status)), size::small + 2, statusColor(r.status), Face::SemiBold);
    chip->addView(t);
    rows_[id]->setRight(chip);
  }

  void showDetail() {
    const std::string& id = current_;
    detail_->clearViews();
    detail_->addView(new Text(tr("diag.test." + id + ".title"), size::heading, col::cream(), Face::ExtraBold));
    auto* h = new Text(tr("app.diag.before"), size::body, col::amber(), Face::ExtraBold);
    h->setMarginTop(10);
    detail_->addView(h);
    detail_->addView(new Text(tr("diag.test." + id + ".about"), size::body - 2, col::cream()));
    if (id == "tcp") detail_->addView(new Text(tr("app.diag.target", {{"target", tcpTarget_}}), size::body - 2, col::muted(), Face::Mono));
    if (id == "tls") detail_->addView(new Text(tr("app.diag.target", {{"target", tlsTarget_}}), size::body - 2, col::muted(), Face::Mono));
    const app::DiagResult& r = results_[id];
    if (r.status != app::DiagStatus::NotRun) {
      auto* rh = new Text(tr("app.diag.result") + ": " + tr(std::string("diag.status.") + app::diagStatusId(r.status)), size::body,
                          statusColor(r.status), Face::ExtraBold);
      rh->setMarginTop(14);
      detail_->addView(rh);
      if (!r.code.empty()) detail_->addView(new Text(tr("app.diag.code", {{"code", r.code}}), size::body - 2, col::cream(), Face::Mono));
      for (const auto& l : r.lines) detail_->addView(new Text(lineText(l), size::small + 2, col::cream()));
      auto* lp = new Text(tr("app.diag.log", {{"path", logPath()}}), size::small, col::muted());
      lp->setMarginTop(8);
      detail_->addView(lp);
    } else {
      auto* b = bubble(mascotLine("diag"), 520);
      b->setMarginTop(20);
      detail_->addView(b);
    }
  }

  void requestRun(const std::string& id) {
    if (worker_.joinable() && running_) return;
    if (ctx().scan && ctx().scan->running()) {
      message(tr("app.diag.busy_scan"));
      return;
    }
    if (needsConfirmation(id)) {
      confirm(tr("app.diag.confirm_title"), tr("diag.test." + id + ".about"), tr("app.diag.confirm"), tr("app.diag.cancel"),
              [this, id] { run(id); });
    } else {
      run(id);
    }
  }

  void run(const std::string& id) {
    worker_.join();
    running_ = true;
    ctx().diagnosticRunning = true;
    results_[id] = {};
    results_[id].status = app::DiagStatus::Running;
    updateRow(id);
    showDetail();
    cancel_ = std::make_shared<CancelToken>();
    std::string tcpTarget = tcpTarget_, tlsTarget = tlsTarget_, logPath = this->logPath();
    auto alive = alive_;
    auto cancel = cancel_;
    worker_.start([this, id, tcpTarget, tlsTarget, logPath, alive, cancel] {
      Platform& p = ctx().svc->platform();
      app::DiagLog log(logPath, &p);
      log.step(id, "start");
      app::DiagResult r = runTest(id, p, log, tcpTarget, tlsTarget, cancel.get());
      log.step(id, std::string("end: ") + app::diagStatusId(r.status));
      brls::sync([this, id, r, alive] {
        ctx().diagResults[id] = r;  // not results_: the screen may be gone
        if (!*alive) return;
        running_ = false;
        ctx().diagnosticRunning = false;
        updateRow(id);
        if (current_ == id) showDetail();
      });
    });
  }

  app::DiagResult runTest(const std::string& id, Platform& p, app::DiagLog& log, const std::string& tcpTarget,
                          const std::string& tlsTarget, const CancelToken* cancel) {
    Services& s = *ctx().svc;
    NetStatus n = s.network();
    Ipv4 gw = n.gateway.value ? n.gateway : n.address;
    if (id == "network") {
      app::NetView v;
      v.ok = n.up;
      v.code = n.code;
      v.address = n.address;
      v.netmask = n.netmask;
      v.gateway = n.gateway;
      std::vector<Message> notes;
      LaunchMode lm = s.launch();
      return app::diagNetwork(v, defaultLocalNetwork(p, 1024, &notes), lm.id, lm.bsdSessions, log);
    }
    if (id == "tcp") {
      app::TcpProbePlan plan;
      plan.target = Ipv4::parse(tcpTarget).value_or(gw);
      return app::diagTcp(p, plan, log, cancel);
    }
    if (id == "ping") return app::diagPing(p, gw, log, cancel);
    if (id == "multicast") return app::diagMulticast(p, app::MulticastPlan{}, log, cancel);
    if (id == "tls") {
      auto colon = tlsTarget.rfind(':');
      Ipv4 a = Ipv4::parse(tlsTarget.substr(0, colon)).value_or(gw);
      unsigned long port = 443;
      if (colon != std::string::npos) parseUint(tlsTarget.substr(colon + 1), 65535, port);
      return app::diagTls(p, a, static_cast<std::uint16_t>(port ? port : 443), ctx().res + "ca/cacert.pem", log);
    }
    if (id == "raw") return s.diagRawSockets(log);
    if (id == "nfc") return s.diagNfc(log, cancel);
    if (id == "bluetooth") return s.diagBluetooth(log);
    if (id == "usb") return s.diagUsb(log);
    return s.diagSystem(log);
  }

  void editTarget() {
    bool tls = current_ == "tls";
    brls::Application::getImeManager()->openForText(
        [this, tls](std::string text) {
          (tls ? tlsTarget_ : tcpTarget_) = text;
          showDetail();
        },
        tr("app.diag.set_target"), tls ? "192.168.1.1:443" : "192.168.1.1", 64, tls ? tlsTarget_ : tcpTarget_);
  }

  void save() {
    app::DiagReportMeta m;
    m.appVersion = version();
    m.commit = commit();
    m.platform = ctx().svc->platform().name();
    m.launchMode = ctx().svc->launch().id;
    m.firmware = ctx().svc->firmwareVersion();
    m.atmosphere = ctx().svc->atmosphereVersion();
    m.mbedtls = tlsLibraryVersion();
    m.createdAt = static_cast<std::int64_t>(std::time(nullptr));
    std::vector<std::pair<std::string, app::DiagResult>> list;
    for (const auto& id : app::diagnosticIds()) list.push_back({id, results_[id]});
    std::string path = app::saveDiagnosticsReport(ctx().dataDir, m, list);
    message(path.empty() ? tr("app.diag.save_failed") : tr("app.diag.saved", {{"path", path}}));
  }

  std::shared_ptr<std::atomic<bool>> alive_;
  // Results live in the app context until Faina closes, so leaving the screen keeps them.
  std::map<std::string, app::DiagResult>& results_ = ctx().diagResults;
  std::map<std::string, Row*> rows_;
  std::string current_, tcpTarget_, tlsTarget_;
  brls::Box* detail_ = nullptr;
  app::Worker worker_;
  std::shared_ptr<CancelToken> cancel_ = std::make_shared<CancelToken>();
  bool running_ = false;
};

}  // namespace

void pushDiagnostics() { brls::Application::pushActivity(new DiagnosticsScreen()); }

}  // namespace faina::ui
