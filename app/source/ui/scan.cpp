// SPDX-License-Identifier: GPL-3.0-or-later
// Network scan: confirmation, live progress, host list, host detail in "study mode".
#include <algorithm>
#include <cstdlib>
#include <ctime>

#include "faina/scan.hpp"

#include "faina/app/lesson.hpp"
#include "faina/app/memory.hpp"
#include "faina/app/storage.hpp"
#include "faina/findings.hpp"
#include "faina/report.hpp"
#include "ui/app_state.hpp"
#include "ui/screens.hpp"
#include "ui/widgets.hpp"

namespace faina::ui {

namespace {

std::string toneOf(const app::HostResult& h, bool finished) {
  auto w = h.worst();
  if (w) return severityTone(*w);
  return finished ? "ok" : "";
}

std::string hostTitle(const app::HostResult& h) { return h.name.empty() ? tr("app.kind." + h.kind) : h.name; }

std::string portsText(std::size_t n) {
  return n == 1 ? tr("app.scan.port_one") : tr("app.scan.ports", {{"count", std::to_string(n)}});
}

std::string paceName() { return tr("app.settings.pace_value." + ctx().settings.pace); }

std::string findingTitle(const Finding& f) { return tr("finding." + f.id + ".title", f.params); }

// ---- scan screen ----------------------------------------------------------------------------

class ScanScreen : public Screen {
 public:
  ScanScreen() : Screen("discover", tr("app.scan.title")) {}
  ~ScanScreen() override { timer_.stop(); }

 protected:
  void build() override {
    setHeaderNote(ctx().scanConfig.network.str());
    auto* top = new brls::Box(brls::Axis::ROW);
    top->setPadding(8, size::gutter, 0, size::gutter);
    top->setAlignItems(brls::AlignItems::FLEX_END);
    auto* left = new brls::Box(brls::Axis::COLUMN);
    left->setGrow(1);
    count_ = new Text("", 44, col::cream(), Face::ExtraBold);
    left->addView(count_);
    step_ = new Text("", size::body, col::muted());
    left->addView(step_);
    top->addView(left);
    runner_ = new Sprite(mascotAtlas(), "run-0", 2);
    runner_->setAnimation({"run-0", "run-1", "run-2", "run-3", "run-4", "run-5"}, 80);
    top->addView(runner_);
    devices_ = new Text("", size::body, col::muted());
    devices_->setMarginLeft(24);
    top->addView(devices_);
    body_->addView(top);
    bar_ = new ProgressBar();
    bar_->setMargins(12, size::gutter, 12, size::gutter);
    body_->addView(bar_);
    status_ = new Text("", size::body, col::cream(), Face::SemiBold);
    status_->setMargins(0, size::gutter, 8, size::gutter);
    body_->addView(status_);

    list_ = new brls::Box(brls::Axis::COLUMN);
    list_->setPadding(0, size::gutter, 0, size::gutter);
    placeholder_ = new Row("host-unknown", tr("app.scan.no_devices"), "", nullptr, 72);
    list_->addView(placeholder_);
    body_->addView(scroller(list_));

    // Buttons stay registered; the hint bar only shows the ones that do something now
    // (updateHints). The handlers check the state themselves.
    action(brls::BUTTON_X, "X", tr("app.nav.stop"), [] { stopScan(); }, false);
    action(brls::BUTTON_Y, "Y", tr("app.nav.save_report"), [] { saveReport(); }, false);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { leave(); }, false);
    hints_->setNote(tr("app.scan.footer", {{"pace", paceName()}}));
    timer_.setCallback([this] { refresh(); });
    timer_.start(200);
    refresh();
  }

 private:
  // A report is worth saving once the scan has ended with something to show.
  static bool canSave(const app::ScanSnapshot& s) {
    return s.state != app::ScanState::Running && (s.state == app::ScanState::Done || !s.hosts.empty());
  }
  static void stopScan() {
    if (ctx().scan && ctx().scan->running()) ctx().scan->stop(app::ScanSession::StopReason::User);
  }
  void leave() {
    stopScan();
    back();
  }
  void updateHints(bool running, bool save) {
    int mode = (running ? 1 : 0) | (save ? 2 : 0);
    if (mode == hintMode_) return;
    hintMode_ = mode;
    hints_->clear();
    if (running) hints_->add("X", tr("app.nav.stop"), [] { stopScan(); });
    if (save) hints_->add("Y", tr("app.nav.save_report"), [] { saveReport(); });
    hints_->add("B", tr("app.nav.back"), [this] { leave(); });
  }

  // Y: into a case (new or recent) or, as in 0.1, a report file of its own.
  static void saveReport() {
    if (!ctx().scan) return;
    if (!canSave(ctx().scan->snapshot())) return;
    std::string json = exportJson(ctx().scan->report());
    std::vector<std::pair<std::string, std::function<void()>>> opts;
    opts.push_back({tr("app.scan.save_case"), [json] {
                      chooseCaseFor(tr("app.scan.save_case"), [json](const std::string& id) {
                        std::string saved = addReportToCase(id, json, ctx().scanConfig.network.str());
                        if (!saved.empty()) message(tr("app.scan.saved_case"));
                      });
                    }});
    opts.push_back({tr("app.scan.save_file"), [json] {
                      char name[64];
                      std::time_t t = std::time(nullptr);
                      std::strftime(name, sizeof name, "reports/scan-%Y%m%d-%H%M%S.json", std::gmtime(&t));
                      std::string path = app::joinPath(ctx().dataDir, name);
                      bool ok = app::writeFileAtomic(path, json);
                      message(ok ? tr("app.scan.saved", {{"path", path}}) : tr("app.scan.save_failed"));
                    }});
    choose(tr("app.nav.save_report"), std::move(opts));
  }

  void refresh() {
    if (!ctx().scan) {
      updateHints(false, false);
      return;
    }
    app::ScanSnapshot s = ctx().scan->snapshot();
    bool finished = s.state != app::ScanState::Running;
    updateHints(!finished, canSave(s));
    count_->setText(tr("app.scan.addresses", {{"done", std::to_string(s.done)}, {"total", std::to_string(s.total)}}));
    step_->setText(tr(std::string("app.scan.step.") + app::scanStepId(s.step)));
    devices_->setText(tr("app.scan.devices", {{"count", std::to_string(s.hosts.size())}}));
    float stepBase = static_cast<float>(static_cast<int>(s.step)) / 4.f;
    float inStep = s.total ? static_cast<float>(s.done) / static_cast<float>(s.total) : 0.f;
    bar_->setProgress(finished ? 1.f : stepBase + inStep / 4.f);
    runner_->setVisibility(finished ? brls::Visibility::INVISIBLE : brls::Visibility::VISIBLE);
    std::string st;
    switch (s.state) {
      case app::ScanState::Running: st = tr("app.scan.state.running") + "  " + mascotLine("scan"); break;
      case app::ScanState::Done:
        st = tr("app.scan.state.done", {{"seconds", std::to_string(s.elapsedMs / 1000)}});
        break;
      case app::ScanState::Stopped: st = tr("app.scan.state.stopped"); break;
      case app::ScanState::NetworkLost: st = tr("app.scan.state.network_lost") + "  " + mascotLine("lost"); break;
      case app::ScanState::Interrupted: st = tr("app.scan.state.interrupted"); break;
      case app::ScanState::Failed: st = tr("app.scan.state.failed", {{"error", tr(s.error)}}); break;
      default: break;
    }
    for (const auto& n : s.notes)
      if (n.id == "note.network_narrowed" || n.id == "note.sleep_resume" || n.id == "note.sleep_clock") st += "\n" + tr(n);
    status_->setText(st);

    if (!s.hosts.empty() && placeholder_) {
      list_->removeView(placeholder_);
      placeholder_ = nullptr;
    }
    for (std::size_t i = 0; i < s.hosts.size(); ++i) {
      const auto& h = s.hosts[i];
      std::string sub = h.host.address.str() + "   ·   " + portsText(h.openPorts.size());
      std::string tone = toneOf(h, finished);
      if (i >= rows_.size()) {
        auto* r = new Row("host-" + h.kind, hostTitle(h), sub, nullptr, 76);
        r->setOnActivate([i] { pushHost(i); });
        list_->addView(r);
        rows_.push_back(r);
        tones_.push_back("");
        if (i == 0) brls::Application::giveFocus(r);
      }
      Row* r = rows_[i];
      r->setIcon(iconAtlas().has("host-" + h.kind) ? "host-" + h.kind : "host-unknown");
      r->setTitle(hostTitle(h));
      r->setSubtitle(sub);
      if (tones_[i] != tone) {
        tones_[i] = tone;
        r->setRight(tone.empty() ? nullptr : toneChip(tone, true));
      }
    }
    if (finished && !announced_) {
      announced_ = true;
      timer_.stop();
    }
  }

  Text *count_ = nullptr, *step_ = nullptr, *devices_ = nullptr, *status_ = nullptr;
  Sprite* runner_ = nullptr;
  ProgressBar* bar_ = nullptr;
  brls::Box* list_ = nullptr;
  Row* placeholder_ = nullptr;
  std::vector<Row*> rows_;
  std::vector<std::string> tones_;
  brls::RepeatingTimer timer_;
  bool announced_ = false;
  int hintMode_ = -1;
};

// ---- host detail ----------------------------------------------------------------------------

class HostScreen : public Screen {
 public:
  explicit HostScreen(app::HostResult host) : Screen("host-" + host.kind, hostTitle(host)), host_(std::move(host)) {
    if (!iconAtlas().has(icon_)) icon_ = "host-unknown";
  }

 protected:
  void build() override {
    setHeaderNote(host_.host.address.str());
    auto* main = new brls::Box(brls::Axis::ROW);
    main->setGrow(1);
    main->setShrink(1);
    auto* left = new brls::Box(brls::Axis::COLUMN);
    left->setWidth(560);
    left->setPadding(0, 0, 0, size::gutter);
    auto* list = new brls::Box(brls::Axis::COLUMN);
    for (std::size_t i = 0; i < host_.findings.size(); ++i) {
      const Finding& f = host_.findings[i];
      std::string port = paramValue(f.params, "port");
      std::string tone = severityTone(f.severity);
      auto* r = new Row(tone, findingTitle(f), f.target, nullptr, 76);
      r->setOnFocus([this, i] { showFinding(i); });
      r->setOnActivate([lesson = f.lesson] { pushLesson(lesson); });
      list->addView(r);
    }
    for (const auto& s : host_.services) {
      bool hasFinding = false;
      for (const auto& f : host_.findings) hasFinding |= paramValue(f.params, "port") == std::to_string(s.port);
      if (hasFinding) continue;
      auto* r = new Row("ok", tr("app.host.port_ok", {{"service", s.service}, {"port", std::to_string(s.port)}}),
                        s.product.empty() ? tr("app.host.port_ok_sub") : s.product + " " + s.version, nullptr, 76);
      app::HostResult* h = &host_;
      std::uint16_t port = s.port;
      r->setOnFocus([this, h, port] { showService(*h->serviceAt(port)); });
      list->addView(r);
    }
    if (host_.findings.empty() && host_.services.empty()) {
      auto* r = new Row("ok", tr("app.host.no_findings"), "", nullptr, 76);
      list->addView(r);
    }
    left->addView(scroller(list));
    auto* mascotRow = new brls::Box(brls::Axis::ROW);
    mascotRow->setAlignItems(brls::AlignItems::FLEX_END);
    mascotRow->setHeight(200);
    auto w = host_.worst();
    std::string face = !w ? "happy" : (*w == Severity::High ? "critical" : "smirk");
    mascotRow->addView(new Sprite(mascotAtlas(), face, 3));
    bubbleSlot_ = new brls::Box(brls::Axis::COLUMN);
    bubbleSlot_->setMarginLeft(16);
    bubbleSlot_->setMarginBottom(60);
    bubbleSlot_->setShrink(1);
    mascotRow->addView(bubbleSlot_);
    left->addView(mascotRow);
    main->addView(left);

    detail_ = new brls::Box(brls::Axis::COLUMN);
    detail_->setPadding(0, size::gutter, 24, 48);
    auto* right = scroller(detail_);
    main->addView(right);
    body_->addView(main);

    action(brls::BUTTON_A, "A", tr("app.nav.lesson"), nullptr);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    if (!host_.findings.empty()) showFinding(0);
    else setBubble(mascotLine("happy"));
  }

 private:
  void setBubble(const std::string& text) {
    bubbleSlot_->clearViews();
    bubbleSlot_->addView(bubble(text, 330));
  }

  void heading(const std::string& t) {
    auto* h = new Text(t, size::body, col::amber(), Face::ExtraBold);
    h->setMarginTop(18);
    h->setMarginBottom(4);
    detail_->addView(h);
  }
  void para(const std::string& t, Face face = Face::Regular, NVGcolor c = col::cream()) {
    detail_->addView(new Text(t, size::body, c, face));
  }

  void showFinding(std::size_t i) {
    const Finding& f = host_.findings[i];
    detail_->clearViews();
    detail_->addView(new Text(findingTitle(f), size::title - 4, col::cream(), Face::ExtraBold));
    detail_->addView(toneChip(severityTone(f.severity), true));
    heading(tr("app.host.seen"));
    para(tr("app.host.target", {{"target", f.target}}));
    if (!f.evidence.empty()) para(tr("app.host.evidence", {{"text", f.evidence}}), Face::Mono);
    app::Reliability rel = app::findingReliability(f, host_);
    para(tr("app.host.reliability", {{"level", tr(std::string("common.confidence.") + confidenceId(rel.level))}}) + " (" +
             tr(rel.reason) + ")",
         Face::Regular, col::muted());
    heading(tr("app.host.why"));
    para(tr("finding." + f.id + ".explain", f.params));
    heading(tr("app.host.fix"));
    para(tr("finding." + f.id + ".fix", f.params));
    app::Lesson l = app::loadLesson(ctx().res + "lessons", ctx().locale, f.lesson);
    auto* lesson = new Row("learn", tr("app.host.lesson", {{"title", l.title}}), tr("app.host.minutes", {{"minutes", std::to_string(l.minutes)}}),
                           nullptr, 70);
    lesson->setMarginTop(20);
    lesson->setOnActivate([id = f.lesson] { pushLesson(id); });
    detail_->addView(lesson);
    std::string quipKey = "finding." + f.id + ".quip";
    setBubble(ctx().cat.has(quipKey) ? tr(quipKey, f.params) : mascotLine("alert"));
  }

  void showService(const ServiceInfo& s) {
    detail_->clearViews();
    detail_->addView(new Text(tr("app.host.port_ok", {{"service", s.service}, {"port", std::to_string(s.port)}}), size::title - 4,
                              col::cream(), Face::ExtraBold));
    detail_->addView(toneChip("ok", true));
    heading(tr("app.host.seen"));
    para(tr("app.host.open"));
    if (!s.product.empty()) para(tr("app.host.product", {{"product", s.product}, {"version", s.version}}));
    para(tr("app.host.confidence", {{"level", tr(std::string("common.confidence.") + confidenceId(s.confidence))}}), Face::Regular,
         col::muted());
    for (const auto& e : s.evidence)
      para(tr("app.host.evidence", {{"text", e.excerpt}}), Face::Mono);
    // A TLS service says whether the scan read its certificate, and if not why (#93).
    std::string target = s.address.str() + ":" + std::to_string(s.port);
    for (const auto& t : host_.tls) {
      if (t.target != target) continue;
      heading(tr("app.host.cert_title"));
      std::string missing = certificateMissing(t);
      if (missing.empty())
        para(tr("app.host.cert_read", {{"subject", t.certificate->chain.front().subject}, {"issuer", t.certificate->chain.front().issuer}}));
      else
        para(missing, Face::Regular, col::amber());
    }
    setBubble(mascotLine("happy"));
  }

  app::HostResult host_;
  brls::Box* detail_ = nullptr;
  brls::Box* bubbleSlot_ = nullptr;
};

}  // namespace

void pushScan() { brls::Application::pushActivity(new ScanScreen()); }

void pushHost(std::size_t index) {
  if (!ctx().scan) return;
  auto s = ctx().scan->snapshot();
  if (index >= s.hosts.size()) return;
  brls::Application::pushActivity(new HostScreen(s.hosts[index]));
}

void startScan() {
  AppContext& c = ctx();
  if (c.scan && c.scan->running()) {
    pushScan();
    return;
  }
  NetStatus n = c.svc->network();
  if (!n.up) {
    message(tr("app.scan.no_network") + "\n\n" + mascotLine("lost"));
    return;
  }
  MemoryInfo m = c.svc->memory();
  if (app::scanMemoryVerdict(m) == app::MemoryVerdict::Low) {
    message(tr("app.scan.memory_low", {{"free", std::to_string(m.heap.free() >> 20)},
                                       {"need", std::to_string(app::kScanMinFreeHeap >> 20)}}));
    return;
  }
  Cidr net = Cidr::fromAddressMask(n.address, n.netmask);
  std::string extra;
  if (net.size() > 1024) {
    Cidr narrowed = Cidr::fromAddressMask(n.address, Ipv4{0xFFFFFF00u});
    extra = "\n\n" + tr("app.scan.too_large", {{"max", "1024"}, {"used", narrowed.str()}});
    net = narrowed;
  }
  auto allowed = checkTarget(net, TargetPolicy{});
  if (!allowed) {
    message(tr(allowed.error()));
    return;
  }
  app::ScanConfig cfg;
  cfg.network = net;
  if (n.gateway.value != 0) cfg.gateway = n.gateway;
  cfg.pace = app::paceOptions(app::paceFromId(c.settings.pace).value_or(app::Pace::Normal), c.svc->launch().applet);
  cfg.signaturesDir = c.res + "signatures";
  cfg.caBundlePath = c.res + "ca/cacert.pem";
#ifndef __SWITCH__
  // PC only, for the loopback test servers (tools/app_shots.py).
  if (const char* ports = std::getenv("FAINA_SCAN_PORTS"))
    if (auto p = parsePortList(ports)) cfg.ports = p.value();
#endif
  std::string count = std::to_string(net.hosts().size());
  confirm(tr("app.scan.confirm_title", {{"network", net.str()}}),
          tr("app.scan.confirm_body", {{"network", net.str()}, {"count", count}, {"pace", paceName()}}) + extra, tr("app.scan.start"),
          tr("app.scan.cancel"), [cfg] {
            AppContext& c2 = ctx();
            c2.scanConfig = cfg;
            c2.scan = std::make_unique<app::ScanSession>(c2.svc->platform(), [] { return ctx().svc->network().up; });
            c2.scan->start(cfg);
            pushScan();
          });
}

}  // namespace faina::ui
