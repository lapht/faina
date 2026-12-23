// SPDX-License-Identifier: GPL-3.0-or-later
// Guest Wi-Fi isolation test (#26): a guided experiment across two networks. The state
// lives in guest-test.json, so sleep, a new address or closing the app lose nothing.
#include <mutex>

#include "faina/app/case_log.hpp"
#include "faina/app/guest_test.hpp"
#include "faina/app/scan_session.hpp"
#include "faina/findings.hpp"
#include "faina/text.hpp"
#include "ui/app_state.hpp"
#include "ui/panes.hpp"
#include "ui/screens.hpp"

namespace faina::ui {

std::string caseNow();

namespace {

constexpr int kProbeTimeoutMs = 2500;

// The system's view of the network, behind the interface the tests simulate.
class SystemNetwork : public app::NetworkSource {
 public:
  std::optional<app::NetworkFingerprint> current() override {
    NetStatus n = ctx().svc->network();
    if (!n.up) return std::nullopt;
    app::NetworkFingerprint f;
    f.address = n.address;
    f.netmask = n.netmask;
    f.gateway = n.gateway;
    for (const auto& d : n.dns) f.dns.push_back(d.address);
    return f;
  }
};

struct GuestRun {
  std::mutex mu;
  bool done = false;
  std::string note;  // why the step could not be done
  std::optional<app::GuestExperiment> result;
  bool indistinct = false;
};
std::shared_ptr<GuestRun> g_run;

std::string refLabel(const app::GuestReference& r) {
  return tr("guest.kind." + r.kind, {{"label", r.label}}) + "  ·  " + r.address.str() + ":" + std::to_string(r.port);
}

std::string verdictTone(app::GuestVerdict v) {
  switch (v) {
    case app::GuestVerdict::NotIsolated: return "risk";
    case app::GuestVerdict::NotReachable: return "ok";
    default: break;
  }
  return "info";
}

class GuestScreen : public PaneScreen {
 public:
  GuestScreen() : PaneScreen("compare", tr("guest.title")) {}
  ~GuestScreen() override { timer_.stop(); }

 protected:
  void build() override {
    buildPanes();
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_X, "X", tr("app.nav.stop"), [] { job("guest").cancel(); }, false);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    timer_.setCallback([this] { poll(); });
    if (job("guest").running() || g_run) timer_.start(250);
    load();
  }
  // From memory: references not saved yet must survive a modal or a lesson (only this
  // screen writes the guest file).
  void resumed() override { rebuild(focused_); }

 private:
  void load() {
    app::LoadedGuest l = app::loadGuest(ctx().dataDir);
    loadError_ = l.error;
    exp_ = l.experiment ? *l.experiment : app::GuestExperiment{};
    if (!l.experiment && exp_.references.empty()) suggestRouter();
    rebuild(0);
  }

  void persist() {
    if (!loadError_.id.empty()) {
      message(tr("guest.not_saved_unreadable"));
      return;
    }
    if (!app::saveGuest(ctx().dataDir, exp_)) message(tr("guest.save_failed"));
  }

  // The router's admin page is the reference most homes have: offered by default.
  void suggestRouter() {
    NetStatus n = ctx().svc->network();
    if (!n.up || n.gateway.value == 0) return;
    exp_.references.push_back({n.gateway, 80, "router_admin", ""});
    exp_.references.push_back({n.gateway, 443, "router_admin", ""});
  }

  void rebuild(std::size_t focus) {
    clearList();
    bool running = job("guest").running();
    setHeaderNote(running ? tr("guest.checking") : tr("guest.step." + std::string(app::guestPhaseId(exp_.phase))));
    if (!loadError_.id.empty()) addListNote(tr(loadError_), col::coral());
    switch (exp_.phase) {
      case app::GuestPhase::Choosing: buildChoosing(); break;
      case app::GuestPhase::WaitingGuest: buildWaiting(); break;
      default: buildResults(); break;
    }
    addRow("learn", tr("guest.lesson"), tr("guest.lesson_sub"), [] { pushLesson("guest-network-isolation"); },
           [this] { showText(tr("guest.cannot_show")); }, 70);
    if (exp_.phase != app::GuestPhase::Choosing)
      addRow("risk", tr("guest.restart"), tr("guest.restart_sub"), [this] { restart(); }, [this] { showText(tr("guest.restart_about")); }, 70);
    focusRow(focus);
  }

  void buildChoosing() {
    addListNote(tr("guest.intro"), col::muted());
    addSection(tr("guest.section.references"));
    for (std::size_t i = 0; i < exp_.references.size(); ++i)
      addRow("host-unknown", refLabel(exp_.references[i]), tr("guest.remove_sub"), [this, i] { removeRef(i); },
             [this] { showText(tr("guest.reference_about")); }, 70);
    if (exp_.references.empty()) addRow("info", tr("guest.no_references"), "", nullptr, [this] { showText(tr("guest.reference_about")); });
    addRow("discover", tr("guest.from_scan"), tr("guest.from_scan_sub"), [this] { fromScan(); }, [this] { showText(tr("guest.reference_about")); }, 70);
    addRow("toolbox", tr("guest.add"), tr("guest.add_sub"), [this] { addByAddress(); }, [this] { showText(tr("guest.reference_about")); }, 70);
    addRow("scan-start", tr("guest.save_refs"), tr("guest.save_refs_sub"), [this] { checkAndSave(); }, [this] { showText(tr("guest.step1_about")); });
  }

  void buildWaiting() {
    addListNote(tr("guest.move_now"), col::amber());
    addRow("scan-start", tr("guest.test_now"), tr("guest.test_now_sub"), [this] { testFromGuest(false); },
           [this] { showText(tr("guest.step2_about")); });
    addSection(tr("guest.section.saved"));
    for (const auto& r : exp_.references) addRow("ok", refLabel(r), tr("guest.answered_main"), nullptr, [this] { showText(tr("guest.reference_about")); }, 70);
  }

  void buildResults() {
    app::GuestVerdict v = exp_.verdict();
    std::string id = app::guestVerdictId(v);
    addRow(verdictTone(v), tr("guest.verdict." + id + ".title"), tr("guest.verdict." + id + ".sub"), nullptr, [this] { showVerdict(); });
    addSection(tr("guest.section.from_guest"));
    for (const auto& c : exp_.fromGuest) {
      const auto& r = exp_.references[c.reference];
      std::string oc = app::refOutcomeId(c.outcome);
      addRow(c.outcome == app::RefOutcome::Reachable ? "risk" : (c.outcome == app::RefOutcome::NotReachable ? "ok" : "info"), refLabel(r),
             tr("guest.outcome." + oc), nullptr, [this, oc] { showText(tr("guest.outcome_about." + oc)); }, 70);
    }
    if (!exp_.confirmFromMain.empty()) {
      addSection(tr("guest.section.confirm"));
      for (const auto& c : exp_.confirmFromMain)
        addRow(c.outcome == app::RefOutcome::Reachable ? "ok" : "warning", refLabel(exp_.references[c.reference]),
               tr(c.outcome == app::RefOutcome::Reachable ? "guest.still_up" : "guest.now_down"), nullptr,
               [this] { showText(tr("guest.confirm_about")); }, 70);
    }
    addRow("compare", tr("guest.confirm"), tr("guest.confirm_sub"), [this] { confirmFromMain(); }, [this] { showText(tr("guest.confirm_about")); }, 70);
    addRow("scan-start", tr("guest.test_again"), tr("guest.test_again_sub"), [this] { testFromGuest(false); },
           [this] { showText(tr("guest.step2_about")); }, 70);
    addRow("report", tr("guest.save_case"), tr("guest.save_case_sub"), [this] { saveToCase(); }, [this] { showText(tr("guest.save_case_about")); }, 70);
  }

  void showText(const std::string& t) {
    clearDetail();
    para(t);
  }

  void showVerdict() {
    app::GuestVerdict v = exp_.verdict();
    std::string id = app::guestVerdictId(v);
    clearDetail();
    detailTitle(tr("guest.verdict." + id + ".title"));
    chip(verdictTone(v));
    para(tr("guest.verdict." + id + ".about"));
    for (const auto& r : exp_.reasons()) para(tr(r), Face::Regular, col::muted());
    if (v == app::GuestVerdict::NotIsolated) {
      heading(tr("app.host.fix"));
      para(tr("finding.guest_not_isolated.fix"));
    }
    heading(tr("guest.cannot_show_title"));
    para(tr("guest.cannot_show"), Face::Regular, col::muted());
  }

  bool busy() {
    if (!job("guest").running()) return false;
    message(tr("guest.busy"));
    return true;
  }

  void removeRef(std::size_t i) {
    if (busy() || i >= exp_.references.size()) return;
    exp_.references.erase(exp_.references.begin() + static_cast<long>(i));
    rebuild(i);
  }

  void addRef(const app::GuestReference& r) {
    for (const auto& x : exp_.references)
      if (x.address == r.address && x.port == r.port) return;
    if (exp_.references.size() >= app::kMaxGuestReferences) {
      message(tr("guest.too_many", {{"max", std::to_string(app::kMaxGuestReferences)}}));
      return;
    }
    exp_.references.push_back(r);
    rebuild(exp_.references.size() - 1);
  }

  void fromScan() {
    if (busy()) return;
    if (!ctx().scan) {
      message(tr("guest.no_scan"));
      return;
    }
    std::vector<std::pair<std::string, std::function<void()>>> opts;
    for (const auto& h : ctx().scan->snapshot().hosts)
      for (const auto& p : h.openPorts) {
        if (opts.size() >= 5) break;
        const ServiceInfo* s = h.serviceAt(p.port);
        std::string label = s ? s->service : tr("app.kind." + h.kind);
        app::GuestReference r{h.host.address, p.port, "scan_service", sanitizeForDisplay(label, 40)};
        opts.push_back({(h.name.empty() ? h.host.address.str() : h.name) + ":" + std::to_string(p.port) + "  " + label,
                        [this, r] { addRef(r); }});
      }
    if (opts.empty()) {
      message(tr("guest.no_scan_services"));
      return;
    }
    choose(tr("guest.from_scan"), std::move(opts));
  }

  void addByAddress() {
    if (busy()) return;
    brls::Application::getImeManager()->openForText(
        [this](std::string text) {
          std::string t = trim(text);
          auto colon = t.rfind(':');
          unsigned long port = 0;
          auto a = Ipv4::parse(t.substr(0, colon));
          if (!a || colon == std::string::npos || !parseUint(t.substr(colon + 1), 65535, port) || port == 0) {
            message(tr("guest.bad_target"));
            return;
          }
          if (!isLocalScope(classify(*a))) {
            message(tr("guest.local_only"));
            return;
          }
          addRef({*a, static_cast<std::uint16_t>(port), "manual", ""});
        },
        tr("guest.add"), tr("guest.add_hint"), 21, "");
  }

  // Runs a step on the job; `step` works on a copy and returns a note id or "".
  void runStep(std::function<std::string(app::GuestExperiment&, app::NetworkSource&, const app::ProbeFn&, const CancelToken*)> step) {
    if (busy()) return;
    auto run = std::make_shared<GuestRun>();
    g_run = run;
    app::GuestExperiment copy = exp_;
    Platform& platform = ctx().svc->platform();
    job("guest").start([run, copy, step, &platform](app::Job& j) mutable {
      SystemNetwork net;
      // Sleep in the middle of the checks makes their timeouts meaningless (#75).
      app::SleepDetector sleep(10000, 10000);
      sleep.reset(platform.monotonicMs(), platform.wallClockUnix());
      std::string note = step(copy, net, app::tcpProbe(platform), &j.token());
      if (note.empty() && sleep.slept(platform.monotonicMs(), platform.wallClockUnix())) note = "note.guest_interrupted";
      std::lock_guard<std::mutex> lock(run->mu);
      run->note = note;
      if (note.empty()) run->result = copy;
      run->indistinct = note == "note.guest_indistinct";
      run->done = true;
    });
    timer_.start(250);
    rebuild(focused_);
  }

  void checkAndSave() {
    if (exp_.references.empty()) {
      message(tr("note.guest_no_reference"));
      return;
    }
    std::string at = caseNow();
    runStep([at](app::GuestExperiment& e, app::NetworkSource& net, const app::ProbeFn& probe, const CancelToken* c) {
      auto checks = app::checkReferences(e.references, probe, kProbeTimeoutMs, c);
      if (isCancelled(c)) return std::string("note.cancelled");
      return app::saveReferences(e, net, checks, at);
    });
  }

  void testFromGuest(bool acceptIndistinct) {
    std::string at = caseNow();
    runStep([at, acceptIndistinct](app::GuestExperiment& e, app::NetworkSource& net, const app::ProbeFn& probe, const CancelToken* c) {
      return app::recordGuestTest(e, net, acceptIndistinct, probe, kProbeTimeoutMs, at, c);
    });
  }

  void confirmFromMain() {
    std::string at = caseNow();
    runStep([at](app::GuestExperiment& e, app::NetworkSource& net, const app::ProbeFn& probe, const CancelToken* c) {
      return app::recordConfirmation(e, net, probe, kProbeTimeoutMs, at, c);
    });
  }

  void poll() {
    if (job("guest").running() || !g_run) {
      if (!g_run) timer_.stop();
      return;
    }
    std::shared_ptr<GuestRun> run = g_run;
    g_run.reset();
    timer_.stop();
    std::lock_guard<std::mutex> lock(run->mu);
    if (run->result) {
      exp_ = *run->result;
      persist();
      rebuild(0);
      return;
    }
    rebuild(focused_);
    if (run->indistinct) {
      confirm(tr("guest.indistinct_title"), tr("note.guest_indistinct"), tr("guest.test_anyway"), tr("hints.cancel"),
              [this] { testFromGuest(true); });
    } else if (!run->note.empty()) {
      message(tr(run->note));
    }
  }

  void restart() {
    if (busy()) return;
    confirm(tr("guest.restart"), tr("guest.restart_confirm"), tr("guest.restart_yes"), tr("hints.cancel"), [this] {
      app::deleteGuest(ctx().dataDir);
      loadError_ = {};
      exp_ = app::GuestExperiment{};
      suggestRouter();
      rebuild(0);
    });
  }

  void saveToCase() {
    app::GuestExperiment e = exp_;
    saveInspection(
        "guest",
        [e](bool) {
          app::ojson refs = app::ojson::array();
          for (const auto& r : e.references)
            refs.push_back({{"address", r.address.str()}, {"port", r.port}, {"kind", r.kind}});
          auto checks = [](const std::vector<app::RefCheck>& v) {
            app::ojson a = app::ojson::array();
            for (const auto& c : v) a.push_back({{"reference", c.reference}, {"outcome", app::refOutcomeId(c.outcome)}});
            return a;
          };
          app::ojson reasons = app::ojson::array();
          for (const auto& r : e.reasons()) reasons.push_back(r.id);
          return app::ojson{{"verdict", app::guestVerdictId(e.verdict())},
                            {"network_change", app::networkChangeId(e.guestChange)},
                            {"main_network", e.main.network().str()},
                            {"guest_network", e.guest ? e.guest->network().str() : std::string()},
                            {"references", refs},
                            {"from_guest", checks(e.fromGuest)},
                            {"confirm_from_main", checks(e.confirmFromMain)},
                            {"reasons", reasons}};
        },
        tr("guest.title"));
  }

  app::GuestExperiment exp_;
  Message loadError_;
  brls::RepeatingTimer timer_;
};

}  // namespace

void pushGuest() { brls::Application::pushActivity(new GuestScreen()); }

}  // namespace faina::ui
