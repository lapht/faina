// SPDX-License-Identifier: GPL-3.0-or-later
// Trust ledger (#30): follow the TLS identity of chosen services and see what changed.
#include <algorithm>
#include <mutex>

#include "faina/app/case_log.hpp"
#include "faina/app/trust_ledger.hpp"
#include "faina/text.hpp"
#include "ui/app_state.hpp"
#include "ui/panes.hpp"
#include "ui/screens.hpp"

namespace faina::ui {

std::string caseNow();

namespace {

std::string stateTone(const app::TrustEntry& e) {
  if (!e.lastError.empty() && e.known.empty()) return "info";
  if (e.state == app::TrustState::Trusted) return "ok";
  return app::identityChangeTone(e.change);
}

std::string entryTitle(const app::TrustEntry& e) {
  std::string t = e.address.str() + ":" + std::to_string(e.port);
  if (!e.name.empty()) t = e.name + "  (" + t + ")";
  return t;
}

std::string entrySub(const app::TrustEntry& e) {
  std::string s = e.pending ? tr("trust.change." + std::string(app::identityChangeId(e.change)) + ".title")
                            : tr(std::string("trust.state.") + app::trustStateId(e.state));
  if (e.pending && e.state == app::TrustState::ToCheck) s += "  ·  " + tr("trust.state.to_check");
  if (e.known.empty() && !e.pending) s = tr("trust.state.never_checked");
  if (!e.lastError.empty()) s += "  ·  " + tr("trust.check_failed_short");
  return s;
}

// Parses "address[:port] [name]".
bool parseTarget(const std::string& text, Ipv4& a, std::uint16_t& port, std::string& name) {
  std::string t = trim(text);
  auto sp = t.find(' ');
  std::string hostPort = t.substr(0, sp);
  name = sp == std::string::npos ? "" : trim(t.substr(sp + 1));
  unsigned long p = 443;
  auto colon = hostPort.rfind(':');
  if (colon != std::string::npos) {
    if (!parseUint(hostPort.substr(colon + 1), 65535, p) || p == 0) return false;
    hostPort = hostPort.substr(0, colon);
  }
  auto parsed = Ipv4::parse(hostPort);
  if (!parsed) return false;
  a = *parsed;
  port = static_cast<std::uint16_t>(p);
  return name.size() <= 253;
}

struct CheckState {
  std::mutex mu;
  app::TrustLedger result;
  std::size_t alarms = 0, failed = 0;
};

// The running check, outside the screen: leaving the screen does not lose the result.
std::shared_ptr<CheckState> g_check;
unsigned g_checkGeneration = 0;

class TrustScreen : public PaneScreen {
 public:
  explicit TrustScreen(std::size_t focus) : PaneScreen("tls", tr("trust.title")), initialFocus_(focus) {}
  ~TrustScreen() override { timer_.stop(); }

 protected:
  void build() override {
    buildPanes();
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_Y, "Y", tr("trust.check_all"), [this] { checkAll(); });
    action(brls::BUTTON_X, "X", tr("app.nav.stop"), [] { job("trust").cancel(); }, false);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    load();
    // The timer runs only while a check does (a running borealis timer must not be
    // destroyed from inside another timer's callback).
    timer_.setCallback([this] { poll(); });
    if (job("trust").running() || g_check) timer_.start(250);
  }
  void resumed() override { rebuild(focused_); }

 private:
  void load() {
    app::LoadedLedger l = app::loadLedger(ctx().dataDir);
    ledger_ = l.ledger;
    loadError_ = l.error;
    rebuild(initialFocus_);
  }

  void persist() {
    // A ledger file Faina could not read (e.g. from a newer version) is never replaced.
    if (!loadError_.id.empty()) {
      message(tr("trust.not_saved_unreadable"));
      return;
    }
    if (!app::saveLedger(ctx().dataDir, ledger_)) message(tr("trust.save_failed"));
  }

  bool busy() {
    if (!job("trust").running()) return false;
    message(tr("trust.busy"));
    return true;
  }

  void rebuild(std::size_t focus) {
    clearList();
    bool running = job("trust").running();
    setHeaderNote(running ? tr("trust.checking", {{"done", std::to_string(job("trust").progress().first)},
                                                   {"total", std::to_string(job("trust").progress().second)}})
                          : tr("trust.count", {{"count", std::to_string(ledger_.entries.size())}}));
    if (!loadError_.id.empty()) addListNote(tr(loadError_), col::coral());
    addRow("scan-start", running ? tr("trust.stop") : tr("trust.check_all"), tr("trust.check_all_sub"),
           [this] { job("trust").running() ? job("trust").cancel() : checkAll(); }, [this] { showAbout(); });
    addRow("discover", tr("trust.from_scan"), tr("trust.from_scan_sub"), [this] { fromScan(); }, [this] { showAbout(); }, 70);
    addRow("toolbox", tr("trust.add"), tr("trust.add_sub"), [this] { addByAddress(); }, [this] { showAbout(); }, 70);
    if (!ledger_.entries.empty()) addSection(tr("trust.section.followed"));
    for (std::size_t i = 0; i < ledger_.entries.size(); ++i)
      addRow(stateTone(ledger_.entries[i]), entryTitle(ledger_.entries[i]), entrySub(ledger_.entries[i]), [this, i] { entryMenu(i); },
             [this, i] { showEntry(i); });
    focusRow(focus);
  }

  void showAbout() {
    clearDetail();
    detailTitle(tr("trust.about_title"));
    para(tr("trust.about"));
    heading(tr("trust.ssh_title"));
    para(tr("trust.ssh"), Face::Regular, col::muted());
  }

  void identityLines(const app::TrustIdentity& id) {
    para(tr("trust.field.issuer") + ": " + id.issuer);
    para(tr("trust.field.not_after") + ": " + id.notAfter);
    para(tr("trust.field.key") + ": " + id.spkiSha256.substr(0, 32), Face::Mono, col::muted());
    para(tr("trust.field.certificate") + ": " + id.certSha256.substr(0, 32), Face::Mono, col::muted());
  }

  void showEntry(std::size_t i) {
    const app::TrustEntry& e = ledger_.entries[i];
    clearDetail();
    detailTitle(entryTitle(e));
    if (!e.lastError.empty())
      para(tr("trust.check_failed", {{"error", tr(e.lastError, {{"target", e.key()}})}}), Face::Regular, col::coral());
    if (e.pending) {
      std::string c = app::identityChangeId(e.change);
      chip(app::identityChangeTone(e.change), tr("trust.change." + c + ".title"));
      para(tr("trust.change." + c + ".summary"));
      heading(tr("trust.what_changed"));
      const app::TrustIdentity& before = e.known[std::min(e.comparedWith, e.known.size() - 1)];
      for (const auto& d : app::identityDifferences(before, *e.pending)) {
        std::string field = paramValue(d, "field");
        std::string before = paramValue(d, "before"), after = paramValue(d, "after");
        if (field == "self_signed") {
          before = tr("case.html." + before);
          after = tr("case.html." + after);
        }
        para(tr("trust.field." + field) + ": " + before + "  →  " + after,
             field == "key" || field == "certificate" ? Face::Mono : Face::Regular);
      }
      heading(tr("trust.causes"));
      for (int n = 1; n <= 5; ++n) {
        std::string k = "trust.change." + c + ".cause." + std::to_string(n);
        if (!ctx().cat.has(k)) break;
        para(std::to_string(n) + ". " + tr(k));
      }
      heading(tr("trust.next"));
      para(tr("trust.next_about"), Face::Regular, col::muted());
      return;
    }
    if (e.known.empty()) {
      para(tr("trust.state.never_checked_about"));
      return;
    }
    chip("ok", tr("trust.state.trusted"));
    para(tr(e.known.size() > 1 ? "trust.known_many" : "trust.known_one", {{"count", std::to_string(e.known.size())}}));
    for (const auto& k : e.known) {
      heading(k.subject.empty() ? tr("trust.identity") : k.subject);
      identityLines(k);
    }
    para(tr("trust.last_check", {{"time", shortTime(e.lastCheck)}}), Face::Regular, col::muted());
  }

  void entryMenu(std::size_t i) {
    if (busy()) return;
    std::vector<std::pair<std::string, std::function<void()>>> opts;
    std::string key = ledger_.entries[i].key();
    if (ledger_.entries[i].pending) {
      opts.push_back({tr("trust.accept"), [this, key] {
                        if (auto* e = ledger_.find(key)) app::acceptPending(*e);
                        persist();
                        rebuild(focused_);
                      }});
      opts.push_back({tr("trust.mark"), [this, key] {
                        if (auto* e = ledger_.find(key)) app::markForCheck(*e);
                        persist();
                        rebuild(focused_);
                      }});
    }
    opts.push_back({tr("trust.check_one"), [this, key] { check({key}); }});
    opts.push_back({tr("trust.save_case"), [this, key] { saveToCase(key); }});
    opts.push_back({tr("trust.unfollow"), [this, key] {
                      ledger_.unfollow(key);
                      persist();
                      rebuild(0);
                    }});
    choose(entryTitle(ledger_.entries[i]), std::move(opts));
  }

  void saveToCase(const std::string& key) {
    const app::TrustEntry* e = ledger_.find(key);
    if (!e) return;
    app::ojson known = app::ojson::array();
    for (const auto& k : e->known)
      known.push_back({{"issuer", k.issuer}, {"not_after", k.notAfter}, {"sha256", k.certSha256}, {"spki_sha256", k.spkiSha256}});
    app::ojson data{{"service", e->key()}, {"state", app::trustStateId(e->state)}, {"known", known}};
    if (e->pending)
      data["pending"] = {{"change", app::identityChangeId(e->change)},
                         {"issuer", e->pending->issuer},
                         {"not_after", e->pending->notAfter},
                         {"sha256", e->pending->certSha256},
                         {"spki_sha256", e->pending->spkiSha256}};
    saveInspection("trust", [data](bool) { return data; }, tr("trust.title"));
  }

  void fromScan() {
    if (busy()) return;
    if (!ctx().scan) {
      message(tr("trust.no_scan"));
      return;
    }
    std::vector<std::pair<std::string, std::function<void()>>> opts;
    auto snap = ctx().scan->snapshot();
    // Every TLS service of the scan. One whose certificate the scan could not read is
    // listed too, with the reason, and checked now when followed (#93).
    for (const auto& h : snap.hosts)
      for (const auto& t : h.tls) {
        if (opts.size() >= 6) break;
        Ipv4 addr = h.host.address;
        auto colon = t.target.rfind(':');
        unsigned long port = 443;
        if (colon != std::string::npos) parseUint(t.target.substr(colon + 1), 65535, port);
        std::string label = (h.name.empty() ? addr.str() : h.name + " (" + addr.str() + ")") + ":" + std::to_string(port);
        std::string missing = certificateMissing(t);
        if (!missing.empty()) {
          std::string target = t.target;
          opts.push_back({label + "  ·  " + tr("trust.scan_no_cert"), [this, addr, port, target, missing] {
                            confirm(tr("trust.scan_no_cert_title"), tr("trust.scan_no_cert_body", {{"target", target}, {"reason", missing}}),
                                    tr("trust.follow_check"), tr("hints.cancel"), [this, addr, port] {
                                      app::TrustEntry* e = ledger_.follow(addr, static_cast<std::uint16_t>(port), "");
                                      if (!e) {
                                        message(tr("trust.full", {{"max", std::to_string(app::kMaxTrustEntries)}}));
                                        return;
                                      }
                                      persist();
                                      check({e->key()});
                                    });
                          }});
          continue;
        }
        CertInfo leaf = t.certificate->chain.front();
        opts.push_back({label, [this, addr, port, leaf] {
                          app::TrustEntry* e = ledger_.follow(addr, static_cast<std::uint16_t>(port), "");
                          if (!e) {
                            message(tr("trust.full", {{"max", std::to_string(app::kMaxTrustEntries)}}));
                            return;
                          }
                          // The scan already saw the certificate: no new connection needed.
                          if (!leaf.sha256.empty()) app::observe(*e, leaf, caseNow());
                          persist();
                          rebuild(rowCount());
                        }});
      }
    if (opts.empty()) {
      message(tr("trust.no_tls_in_scan"));
      return;
    }
    choose(tr("trust.from_scan"), std::move(opts));
  }

  void addByAddress() {
    if (busy()) return;
    brls::Application::getImeManager()->openForText(
        [this](std::string text) {
          Ipv4 a;
          std::uint16_t port = 443;
          std::string name;
          if (!parseTarget(text, a, port, name)) {
            message(tr("trust.bad_target"));
            return;
          }
          if (!isLocalScope(classify(a))) {
            message(tr("trust.local_only"));
            return;
          }
          if (!ledger_.follow(a, port, name)) {
            message(tr("trust.full", {{"max", std::to_string(app::kMaxTrustEntries)}}));
            return;
          }
          persist();
          check({ledger_.entries.back().key()});
        },
        tr("trust.add"), tr("trust.add_hint"), 280, "");
  }

  void checkAll() {
    std::vector<std::string> keys;
    for (const auto& e : ledger_.entries) keys.push_back(e.key());
    if (keys.empty()) {
      message(tr("trust.nothing_to_check"));
      return;
    }
    check(keys);
  }

  // One service at a time: one socket, so it also fits the few BSD sessions of applet mode.
  void check(std::vector<std::string> keys) {
    if (busy()) return;
    auto state = std::make_shared<CheckState>();
    state->result = ledger_;
    Platform& platform = ctx().svc->platform();
    std::string at = caseNow();
    g_check = state;
    g_checkGeneration = job("trust").generation();
    timer_.start(250);
    job("trust").start([state, keys, &platform, at](app::Job& j) {
      std::size_t done = 0;
      for (const auto& k : keys) {
        if (j.cancelled()) break;
        j.setProgress(done, keys.size());
        app::TrustEntry copy;
        {
          std::lock_guard<std::mutex> lock(state->mu);
          app::TrustEntry* e = state->result.find(k);
          if (!e) continue;
          copy = *e;
        }
        app::Observation o = app::checkEntry(platform, copy, at);
        std::lock_guard<std::mutex> lock(state->mu);
        if (app::TrustEntry* e = state->result.find(k)) *e = copy;
        state->alarms += o.alarm;
        state->failed += !copy.lastError.empty();
        ++done;
      }
      j.setProgress(done, keys.size());
    });
    rebuild(focused_);
  }

  void poll() {
    bool running = job("trust").running();
    if (running) {
      auto p = job("trust").progress();
      setHeaderNote(tr("trust.checking", {{"done", std::to_string(p.first)}, {"total", std::to_string(p.second)}}));
      return;
    }
    if (!g_check || job("trust").generation() == g_checkGeneration) {
      if (!g_check) timer_.stop();
      return;
    }
    std::shared_ptr<CheckState> s = g_check;
    g_check.reset();
    timer_.stop();
    {
      std::lock_guard<std::mutex> lock(s->mu);
      ledger_ = s->result;
    }
    persist();
    rebuild(focused_);
    if (s->alarms > 0)
      message(tr("trust.changes_found", {{"count", std::to_string(s->alarms)}}));
    else if (s->failed > 0)
      message(tr("trust.some_failed", {{"count", std::to_string(s->failed)}}));
  }

  std::size_t initialFocus_ = 0;
  app::TrustLedger ledger_;
  Message loadError_;
  brls::RepeatingTimer timer_;
};

}  // namespace

void pushTrust(std::size_t focus) { brls::Application::pushActivity(new TrustScreen(focus)); }

}  // namespace faina::ui
