// SPDX-License-Identifier: GPL-3.0-or-later
// Case log (#29): list of cases, one case (reports, finding statuses, notes, tool
// results, export), comparison of two reports, and "save the scan to a case".
#include <algorithm>

#include "faina/app/case_log.hpp"
#include "faina/findings.hpp"
#include "faina/report.hpp"
#include "faina/text.hpp"
#include "faina/tls.hpp"
#include "ui/app_state.hpp"
#include "ui/panes.hpp"
#include "ui/screens.hpp"

namespace faina::ui {

app::CaseStore caseStore() { return app::CaseStore(ctx().dataDir); }

std::string caseNow() {
  std::int64_t now = ctx().svc->platform().wallClockUnix();
  return app::caseTime(now, isClockPlausible(now));
}

std::string caseTitle(const app::Case& c) {
  if (!c.title.empty()) return c.title;
  return tr("case.untitled_on", {{"date", shortTime(c.createdAt)}});
}

app::Case newCaseNow(const std::string& title) {
  app::Case c;
  c.id = app::newCaseId([](std::uint8_t* b, std::size_t n) { return ctx().svc->platform().randomBytes(b, n); });
  c.title = app::cleanUserText(title, app::kMaxCaseTitleBytes);
  c.createdAt = c.updatedAt = caseNow();
  return c;
}

bool saveCase(const app::Case& c, int migratedFrom) {
  bool ok = caseStore().save(c, migratedFrom);
  if (!ok) message(tr("case.save_failed"));
  return ok;
}

namespace {

std::string hostLabel(const ScanViewHost& h) {
  if (!h.names.empty()) return *h.names.begin() + " (" + h.address.str() + ")";
  return h.address.str();
}

std::string reportLine(const app::CaseReport& r) { return tr("case.report_title", {{"id", r.id}}); }

std::string reportSub(const app::CaseReport& r) {
  ScanView v = r.view();
  std::size_t ports = 0;
  for (const auto& h : v.hosts) ports += h.ports.size();
  std::string s = shortTime(r.startedAt()) + "  ·  " +
                  tr("case.report_sub", {{"hosts", std::to_string(v.hosts.size())}, {"ports", std::to_string(ports)}});
  if (v.cancelled) s += "  ·  " + tr("case.report_partial");
  return s;
}

std::string statusText(app::FindingStatus s) { return tr(std::string("case.status.") + app::findingStatusId(s)); }

std::string statusTone(app::FindingStatus s, Severity sev) {
  switch (s) {
    case app::FindingStatus::Fixed:
    case app::FindingStatus::FalsePositive:
      return "ok";
    case app::FindingStatus::Accepted:
      return "info";
    case app::FindingStatus::Open:
      break;
  }
  return severityTone(sev);
}

std::string firstLine(const std::string& s, std::size_t max) {
  std::string l = s.substr(0, s.find('\n'));
  if (l.size() > max) l = l.substr(0, max) + "...";
  return l;
}

void inspectionLines(const app::ojson& v, const std::string& prefix, std::vector<std::string>& out, int depth) {
  if (depth > 6 || out.size() > 60) return;
  if (v.is_object() && v.contains("masked")) {
    std::size_t len = 0;
    bool masked = false;
    app::maskedText(v, &masked, &len);
    out.push_back(prefix + tr("case.masked", {{"length", std::to_string(len)}}));
    return;
  }
  if (v.is_object()) {
    for (auto it = v.begin(); it != v.end(); ++it) {
      if (it.value().is_primitive()) {
        std::string val = it.value().is_string() ? it.value().get<std::string>() : it.value().dump();
        out.push_back(prefix + sanitizeForDisplay(it.key(), 40) + ": " + sanitizeForDisplay(val, 200));
      } else {
        out.push_back(prefix + sanitizeForDisplay(it.key(), 40) + ":");
        inspectionLines(it.value(), prefix + "  ", out, depth + 1);
      }
    }
  } else if (v.is_array()) {
    for (const auto& x : v) inspectionLines(x, prefix + "- ", out, depth + 1);
  } else {
    out.push_back(prefix + sanitizeForDisplay(v.is_string() ? v.get<std::string>() : v.dump(), 200));
  }
}

// ---- comparison ------------------------------------------------------------------------------

class CompareScreen : public PaneScreen {
 public:
  CompareScreen(app::Case c, std::size_t before, std::size_t after)
      : PaneScreen("compare", tr("case.compare.title")), case_(std::move(c)), before_(before), after_(after) {}

 protected:
  void build() override {
    const auto& ra = case_.reports[before_];
    const auto& rb = case_.reports[after_];
    setHeaderNote(ra.id + " → " + rb.id);
    a_ = ra.view();
    b_ = rb.view();
    d_ = compareScans(a_, b_);
    buildPanes(560);
    for (const auto& n : d_.notes)
      if (n.id != "note.compare_missing_meaning") addListNote(tr(n), col::muted());
    addRow("compare", tr("case.compare.summary"),
           tr("case.compare.summary_sub", {{"added", std::to_string(d_.added.size())},
                                           {"missing", std::to_string(d_.missing.size())},
                                           {"changed", std::to_string(changedCount())}}),
           nullptr, [this] { showSummary(); });
    for (auto k : d_.added) {
      const ScanViewHost& h = b_.hosts[k];
      addRow("info", tr("case.compare.added", {{"host", hostLabel(h)}}), portsLine(h), nullptr, [this, k] { showAdded(k); });
    }
    for (auto i : d_.missing) {
      const ScanViewHost& h = a_.hosts[i];
      addRow("warning", tr("case.compare.missing", {{"host", hostLabel(h)}}), tr("case.compare.missing_sub"), nullptr,
             [this, i] { showMissing(i); });
    }
    for (std::size_t m = 0; m < d_.matched.size(); ++m) {
      const HostDiff& hd = d_.matched[m];
      if (hd.unchanged() && hd.confidence == Confidence::High) continue;
      std::string sub = changeLine(hd);
      std::string icon = !hd.opened.empty() || !hd.findingsNew.empty() ? "warning" : (hd.unchanged() ? "info" : "ok");
      addRow(icon, hostLabel(b_.hosts[hd.after]), sub, nullptr, [this, m] { showMatched(m); });
    }
    if (d_.empty()) addRow("ok", tr("case.compare.nothing"), "", nullptr, [this] { showSummary(); });
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    showSummary();
  }

 private:
  std::size_t changedCount() const {
    return static_cast<std::size_t>(std::count_if(d_.matched.begin(), d_.matched.end(), [](const HostDiff& h) { return !h.unchanged(); }));
  }
  std::string portsLine(const ScanViewHost& h) const {
    std::string s;
    for (const auto& kv : h.ports) s += (s.empty() ? "" : ", ") + std::to_string(kv.first);
    return s.empty() ? tr("case.compare.no_open_ports") : tr("case.compare.ports", {{"ports", s}});
  }
  std::string changeLine(const HostDiff& hd) const {
    std::vector<std::string> parts;
    if (hd.addressChanged) parts.push_back(tr("case.compare.part_moved"));
    if (!hd.opened.empty()) parts.push_back(tr("case.compare.part_opened", {{"count", std::to_string(hd.opened.size())}}));
    if (!hd.closed.empty()) parts.push_back(tr("case.compare.part_closed", {{"count", std::to_string(hd.closed.size())}}));
    if (!hd.changed.empty()) parts.push_back(tr("case.compare.part_changed", {{"count", std::to_string(hd.changed.size())}}));
    if (hd.confidence != Confidence::High) parts.push_back(tr("case.compare.part_uncertain"));
    std::string s;
    for (const auto& p : parts) s += (s.empty() ? "" : "  ·  ") + p;
    return s;
  }
  void showSummary() {
    clearDetail();
    detailTitle(tr("case.compare.summary"));
    para(tr("case.compare.between", {{"before", shortTime(case_.reports[before_].startedAt())},
                                     {"after", shortTime(case_.reports[after_].startedAt())}}));
    heading(tr("case.compare.how_title"));
    para(tr("case.compare.how"));
    heading(tr("case.compare.missing_title"));
    para(tr("note.compare_missing_meaning"));
  }
  void showAdded(std::size_t k) {
    clearDetail();
    detailTitle(tr("case.compare.added", {{"host", hostLabel(b_.hosts[k])}}));
    para(portsLine(b_.hosts[k]));
    para(d_.beforeComplete ? tr("case.compare.added_about") : tr("case.compare.added_maybe"), Face::Regular, col::muted());
  }
  void showMissing(std::size_t i) {
    clearDetail();
    detailTitle(tr("case.compare.missing", {{"host", hostLabel(a_.hosts[i])}}));
    para(tr("note.compare_missing_meaning"));
    if (!d_.afterComplete) para(tr("note.compare_after_incomplete"), Face::Regular, col::muted());
  }
  void showMatched(std::size_t m) {
    const HostDiff& hd = d_.matched[m];
    std::string host = hostLabel(b_.hosts[hd.after]);
    clearDetail();
    detailTitle(host);
    chip(hd.confidence == Confidence::High ? "ok" : "info",
         tr(std::string("case.confidence.") + confidenceId(hd.confidence)));
    para(tr(std::string("case.basis.") + matchBasisId(hd.basis)), Face::Regular, col::muted());
    if (hd.addressChanged)
      para(tr("case.compare.moved", {{"before", a_.hosts[hd.before].address.str()}, {"host", host}}));
    for (const auto& p : hd.opened)
      para(tr(p.proven ? "case.compare.opened" : "case.compare.opened_maybe", {{"host", host}, {"port", std::to_string(p.port)}}));
    for (const auto& p : hd.closed)
      para(tr(p.proven ? "case.compare.closed" : "case.compare.not_seen", {{"host", host}, {"port", std::to_string(p.port)}}));
    for (const auto& c : hd.changed)
      para(tr("case.compare.changed", {{"host", host}, {"port", std::to_string(c.port)},
                                       {"before", c.before.product + " " + c.before.version},
                                       {"after", c.after.product + " " + c.after.version}}));
    for (const auto& f : hd.findingsNew)
      para(tr("case.compare.finding_new", {{"finding", tr("finding." + f.first + ".title", {{"port", std::to_string(f.second)}})}}));
    for (const auto& f : hd.findingsGone)
      para(tr("case.compare.finding_gone", {{"finding", tr("finding." + f.first + ".title", {{"port", std::to_string(f.second)}})}}));
    if (hd.unchanged()) para(tr("case.compare.same_but_unsure"));
  }

  app::Case case_;
  std::size_t before_, after_;
  ScanView a_, b_;
  ScanDiff d_;
};

// ---- one case --------------------------------------------------------------------------------

class CaseScreen : public PaneScreen {
 public:
  CaseScreen(app::Case c, int migratedFrom) : PaneScreen("report", caseTitle(c)), case_(std::move(c)), migratedFrom_(migratedFrom) {}

 protected:
  void build() override {
    buildPanes();
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    rebuild(0);
  }

 private:
  bool persist() {
    if (!saveCase(case_, migratedFrom_)) return false;
    migratedFrom_ = app::kCaseSchemaVersion;
    return true;
  }

  void rebuild(std::size_t focus) {
    clearList();
    setHeaderNote(tr("case.reports_count", {{"count", std::to_string(case_.reports.size())}}));
    if (migratedFrom_ != app::kCaseSchemaVersion) addListNote(tr("case.migrated"), col::amber());
    addSection(tr("case.section.reports"));
    for (std::size_t i = 0; i < case_.reports.size(); ++i)
      addRow("report", reportLine(case_.reports[i]), reportSub(case_.reports[i]), [this, i] { reportMenu(i); },
             [this, i] { showReport(i); });
    if (case_.reports.empty())
      addRow("info", tr("case.no_reports"), tr("case.no_reports_sub"), nullptr, [this] { showText(tr("case.no_reports_sub")); });
    if (case_.reports.size() >= 2) {
      std::size_t n = case_.reports.size();
      addRow("compare", tr("case.compare_last"),
             tr("case.compare_pair", {{"before", case_.reports[n - 2].id}, {"after", case_.reports[n - 1].id}}),
             [this, n] { brls::Application::pushActivity(new CompareScreen(case_, n - 2, n - 1)); },
             [this] { showText(tr("case.compare.how")); });
    }

    rows_cache_ = app::caseFindingRows(case_);
    std::size_t open = 0;
    for (const auto& r : rows_cache_) open += r.status == app::FindingStatus::Open && r.inLatest;
    addSection(tr("case.section.findings", {{"open", std::to_string(open)}}));
    for (std::size_t i = 0; i < rows_cache_.size(); ++i) {
      const auto& r = rows_cache_[i];
      std::string sub = r.target + "  ·  " + statusText(r.status);
      if (!r.inLatest) sub += "  ·  " + tr("case.not_in_latest");
      addRow(statusTone(r.status, r.severity), tr("finding." + r.id + ".title", r.params), sub, [this, i] { statusMenu(i); },
             [this, i] { showFinding(i); });
    }
    if (rows_cache_.empty()) addRow("ok", tr("case.no_findings"), "", nullptr, [this] { showText(tr("case.no_findings_sub")); });

    addSection(tr("case.section.notes"));
    for (std::size_t i = 0; i < case_.notes.size(); ++i)
      addRow("hash", firstLine(case_.notes[i].text, 40), shortTime(case_.notes[i].at), [this, i] { noteMenu(i); },
             [this, i] { showText(case_.notes[i].text); }, 70);
    addRow("toolbox", tr("case.add_note"), tr("case.add_note_sub"), [this] { addNote(); },
           [this] { showText(tr("case.add_note_sub")); }, 70);

    if (!case_.inspections.empty()) {
      addSection(tr("case.section.tools"));
      for (std::size_t i = 0; i < case_.inspections.size(); ++i)
        addRow("services", tr("case.tool." + case_.inspections[i].tool), shortTime(case_.inspections[i].at), [this, i] { inspectionMenu(i); },
               [this, i] { showInspection(i); }, 70);
    }

    addSection(tr("case.section.case"));
    addRow("report", tr("case.export"), tr("case.export_sub"), [this] { exportCase(); }, [this] { showText(tr("case.export_about")); }, 70);
    addRow("language", tr("case.rename"), caseTitle(case_), [this] { rename(); }, [this] { showText(tr("case.privacy_notice")); }, 70);
    addRow("info", tr(case_.revealValues ? "case.values_kept" : "case.values_masked"), tr("case.values_sub"),
           [this] { toggleReveal(); }, [this] { showText(tr("case.values_about")); }, 70);
    addRow("risk", tr("case.delete"), tr("case.delete_sub"), [this] { deleteCase(); }, [this] { showText(tr("case.privacy_notice")); }, 70);
    focusRow(focus);
  }

  void showText(const std::string& t) {
    clearDetail();
    para(t);
  }

  void showReport(std::size_t i) {
    const auto& r = case_.reports[i];
    ScanView v = r.view();
    clearDetail();
    detailTitle(reportLine(r));
    para(reportSub(r));
    if (!v.network.empty()) para(tr("case.report_network", {{"network", v.network}}), Face::Regular, col::muted());
    para(tr("case.report_added", {{"time", shortTime(r.addedAt)}}), Face::Regular, col::muted());
    heading(tr("case.report_devices"));
    std::size_t shown = 0;
    for (const auto& h : v.hosts) {
      if (++shown > 14) {
        para(tr("case.and_more", {{"count", std::to_string(v.hosts.size() - 14)}}), Face::Regular, col::muted());
        break;
      }
      std::string ports;
      for (const auto& kv : h.ports) ports += (ports.empty() ? "" : ", ") + std::to_string(kv.first);
      para(hostLabel(h) + (ports.empty() ? "" : "  ·  " + ports), Face::Mono);
    }
  }

  void showFinding(std::size_t i) {
    const auto& r = rows_cache_[i];
    clearDetail();
    detailTitle(tr("finding." + r.id + ".title", r.params));
    chip(severityTone(r.severity));
    para(tr("app.host.target", {{"target", r.target}}));
    heading(tr("case.status_title"));
    para(statusText(r.status));
    para(tr(std::string("case.status_about.") + app::findingStatusId(r.status)), Face::Regular, col::muted());
    if (!r.inLatest) para(tr("case.not_in_latest_about"), Face::Regular, col::muted());
    heading(tr("app.host.why"));
    para(tr("finding." + r.id + ".explain", r.params));
  }

  void showInspection(std::size_t i) {
    const auto& in = case_.inspections[i];
    clearDetail();
    detailTitle(tr("case.tool." + in.tool));
    para(shortTime(in.at), Face::Regular, col::muted());
    std::vector<std::string> lines;
    inspectionLines(in.data, "", lines, 0);
    std::string text;
    for (const auto& l : lines) text += l + "\n";
    para(text, Face::Mono);
  }

  void reportMenu(std::size_t i) {
    std::vector<std::pair<std::string, std::function<void()>>> opts;
    if (i > 0)
      opts.push_back({tr("case.compare_previous", {{"id", case_.reports[i - 1].id}}),
                      [this, i] { brls::Application::pushActivity(new CompareScreen(case_, i - 1, i)); }});
    opts.push_back({tr("case.remove_report"), [this, i] {
                      confirm(tr("case.remove_report"), tr("case.remove_report_confirm", {{"id", case_.reports[i].id}}), tr("hints.delete"),
                              tr("hints.cancel"), [this, i] {
                                case_.reports.erase(case_.reports.begin() + static_cast<long>(i));
                                case_.updatedAt = caseNow();
                                persist();
                                rebuild(0);
                              });
                    }});
    choose(reportLine(case_.reports[i]), std::move(opts));
  }

  void statusMenu(std::size_t i) {
    std::vector<std::pair<std::string, std::function<void()>>> opts;
    for (app::FindingStatus s : app::allFindingStatuses())
      opts.push_back({statusText(s), [this, i, s] {
                        const auto& r = rows_cache_[i];
                        case_.setStatus(r.id, r.target, s, caseNow());
                        case_.updatedAt = caseNow();
                        persist();
                        rebuild(focused_);
                      }});
    choose(tr("case.set_status"), std::move(opts));
  }

  void noteMenu(std::size_t i) {
    choose(firstLine(case_.notes[i].text, 40), {{tr("case.delete_note"), [this, i] {
                                                   case_.notes.erase(case_.notes.begin() + static_cast<long>(i));
                                                   case_.updatedAt = caseNow();
                                                   persist();
                                                   rebuild(0);
                                                 }}});
  }

  void inspectionMenu(std::size_t i) {
    choose(tr("case.tool." + case_.inspections[i].tool), {{tr("case.delete_result"), [this, i] {
                                                             case_.inspections.erase(case_.inspections.begin() + static_cast<long>(i));
                                                             case_.updatedAt = caseNow();
                                                             persist();
                                                             rebuild(0);
                                                           }}});
  }

  void addNote() {
    brls::Application::getImeManager()->openForText(
        [this](std::string text) {
          if (!case_.addNote(text, caseNow())) {
            message(tr(case_.notes.size() >= app::kMaxCaseNotes ? "case.notes_full" : "case.note_empty"));
            return;
          }
          persist();
          rebuild(focused_);
        },
        tr("case.add_note"), tr("case.add_note_sub"), static_cast<int>(app::kMaxCaseNoteBytes), "");
  }

  void rename() {
    brls::Application::getImeManager()->openForText(
        [this](std::string text) {
          case_.title = app::cleanUserText(text, app::kMaxCaseTitleBytes);
          case_.updatedAt = caseNow();
          persist();
          rebuild(focused_);
        },
        tr("case.rename"), tr("case.title_hint"), static_cast<int>(app::kMaxCaseTitleBytes), case_.title);
  }

  void toggleReveal() {
    auto apply = [this] {
      case_.revealValues = !case_.revealValues;
      case_.updatedAt = caseNow();
      persist();
      rebuild(focused_);
    };
    // Keeping values is a choice the user confirms; masking again needs no confirmation.
    if (case_.revealValues) apply();
    else confirm(tr("case.values_kept"), tr("case.values_confirm"), tr("case.values_keep"), tr("hints.cancel"), apply);
  }

  void exportCase() {
    auto paths = caseStore().exportCase(case_, [](const std::string& k, const Params& p) { return tr(k, p); });
    if (paths.size() != 2) {
      message(tr("case.export_failed"));
      return;
    }
    message(tr("case.exported", {{"json", paths[0]}, {"html", paths[1]}}));
  }

  void deleteCase() {
    confirm(tr("case.delete"), tr("case.delete_confirm", {{"title", caseTitle(case_)}}), tr("hints.delete"), tr("hints.cancel"), [this] {
      bool ok = caseStore().remove(case_.id);
      back();
      if (!ok) message(tr("case.delete_failed"));
    });
  }

  app::Case case_;
  int migratedFrom_;
  std::vector<app::CaseFindingRow> rows_cache_;
};

// ---- list of cases ---------------------------------------------------------------------------

class CasesScreen : public PaneScreen {
 public:
  CasesScreen() : PaneScreen("report", tr("case.list_title")) {}

 protected:
  void build() override {
    buildPanes();
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_X, "X", tr("case.delete_all"), [this] { deleteAll(); });
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    rebuild();
  }
  void resumed() override { rebuild(); }

 private:
  void rebuild() {
    std::size_t keep = focused_;
    clearList();
    auto store = caseStore();
    cases_ = store.list();
    setHeaderNote(tr("case.count", {{"count", std::to_string(cases_.size())}}));
    addListNote(tr("case.privacy_notice"), col::muted());
    addRow("scan-start", tr("case.new"), tr("case.new_sub"), [this] { newCase(); }, [this] { showAbout(); });
    auto legacy = store.legacyReports();
    if (!legacy.empty())
      addRow("report", tr("case.import", {{"count", std::to_string(legacy.size())}}), tr("case.import_sub"), [this] { importLegacy(); },
             [this] { showText(tr("case.import_about")); });
    for (std::size_t i = 0; i < cases_.size(); ++i) {
      const auto& s = cases_[i];
      if (!s.readable) {
        addRow("warning", tr("case.unreadable", {{"id", s.id}}), tr(s.error), [this, i] { unreadableMenu(i); },
               [this, i] { showText(tr(cases_[i].error) + "\n\n" + tr("case.unreadable_about")); });
        continue;
      }
      std::string title = s.title.empty() ? tr("case.untitled") : s.title;
      std::string sub = tr("case.summary", {{"reports", std::to_string(s.reports)}, {"open", std::to_string(s.open)},
                                            {"time", shortTime(s.updatedAt)}});
      addRow("report", title, sub, [this, i] { open(cases_[i].id); }, [this, i] { showCase(i); });
    }
    focusRow(keep);
  }

  void showText(const std::string& t) {
    clearDetail();
    para(t);
  }
  void showAbout() {
    clearDetail();
    detailTitle(tr("case.about_title"));
    para(tr("case.about"));
    heading(tr("case.privacy_title"));
    para(tr("case.privacy_notice"));
    para(tr("case.where", {{"path", caseStore().dir()}}), Face::Mono, col::muted());
  }
  void showCase(std::size_t i) {
    const auto& s = cases_[i];
    clearDetail();
    detailTitle(s.title.empty() ? tr("case.untitled") : s.title);
    para(tr("case.summary", {{"reports", std::to_string(s.reports)}, {"open", std::to_string(s.open)}, {"time", shortTime(s.updatedAt)}}));
    if (s.from != app::Recovered::Main) para(tr("case.recovered"), Face::Regular, col::amber());
  }

  void open(const std::string& id) {
    app::Recovered from = app::Recovered::Main;
    app::CaseLoad l = caseStore().load(id, &from);
    if (!l.value) {
      message(tr(l.error));
      return;
    }
    brls::Application::pushActivity(new CaseScreen(*l.value, l.fromVersion));
  }

  void newCase() {
    if (cases_.size() >= app::kMaxCases) {
      message(tr("case.too_many", {{"max", std::to_string(app::kMaxCases)}}));
      return;
    }
    brls::Application::getImeManager()->openForText(
        [this](std::string text) {
          app::Case c = newCaseNow(text);
          if (saveCase(c, app::kCaseSchemaVersion)) brls::Application::pushActivity(new CaseScreen(c, app::kCaseSchemaVersion));
        },
        tr("case.new"), tr("case.title_hint"), static_cast<int>(app::kMaxCaseTitleBytes), "");
  }

  void importLegacy() {
    auto files = caseStore().legacyReports();
    app::Case c = newCaseNow(tr("case.imported_title"));
    std::size_t bad = 0;
    for (const auto& f : files) {
      auto text = app::readFile(f, app::kMaxCaseBytes);
      // Oldest first; files that are not v1 reports are left where they are.
      if (!text || !c.addReport(*text, caseNow())) ++bad;
    }
    if (c.reports.empty()) {
      message(tr("case.import_none"));
      return;
    }
    if (!saveCase(c, app::kCaseSchemaVersion)) return;
    message(tr("case.imported", {{"count", std::to_string(c.reports.size())}, {"skipped", std::to_string(bad)}}));
    rebuild();
  }

  void unreadableMenu(std::size_t i) {
    std::string id = cases_[i].id;
    choose(tr("case.unreadable", {{"id", id}}), {{tr("case.delete"), [this, id] {
                                                   confirm(tr("case.delete"), tr("case.delete_unreadable_confirm"), tr("hints.delete"),
                                                           tr("hints.cancel"), [this, id] {
                                                             caseStore().remove(id);
                                                             rebuild();
                                                           });
                                                 }}});
  }

  void deleteAll() {
    if (cases_.empty()) return;
    confirm(tr("case.delete_all"), tr("case.delete_all_confirm", {{"count", std::to_string(cases_.size())}}), tr("hints.delete"),
            tr("hints.cancel"), [this] {
              bool ok = caseStore().removeAll();
              rebuild();
              message(tr(ok ? "case.deleted_all" : "case.delete_failed"));
            });
  }

  std::vector<app::CaseSummary> cases_;
};

}  // namespace

void pushCases() { brls::Application::pushActivity(new CasesScreen()); }

bool openCase(const std::string& id) {
  app::CaseLoad l = caseStore().load(id);
  if (!l.value) return false;
  brls::Application::pushActivity(new CaseScreen(*l.value, l.fromVersion));
  return true;
}

void pushCompareLatest(const std::string& id) {
  app::CaseLoad l = caseStore().load(id);
  if (!l.value || l.value->reports.size() < 2) return;
  std::size_t n = l.value->reports.size();
  brls::Application::pushActivity(new CompareScreen(*l.value, n - 2, n - 1));
}

std::string addReportToCase(const std::string& id, const std::string& reportJson, const std::string& newTitle) {
  app::Case c;
  int from = app::kCaseSchemaVersion;
  if (id.empty()) {
    c = newCaseNow(newTitle);
  } else {
    app::CaseLoad l = caseStore().load(id);
    if (!l.value) {
      message(tr(l.error));
      return {};
    }
    c = *l.value;
    from = l.fromVersion;
  }
  if (!c.addReport(reportJson, caseNow())) {
    message(tr("case.full", {{"max", std::to_string(app::kMaxCaseReports)}}));
    return {};
  }
  if (!saveCase(c, from)) return {};
  return c.id;
}

void saveInspection(const std::string& tool, const std::function<app::ojson(bool reveal)>& build, const std::string& newTitle) {
  chooseCaseFor(tr("case.save_result"), [tool, build, newTitle](const std::string& id) {
    app::Case c;
    int from = app::kCaseSchemaVersion;
    if (id.empty()) {
      c = newCaseNow(newTitle);
    } else {
      app::CaseLoad l = caseStore().load(id);
      if (!l.value) {
        message(tr(l.error));
        return;
      }
      c = *l.value;
      from = l.fromVersion;
    }
    // Personal values follow the case's choice (masked unless the user keeps them, #28).
    c.addInspection(tool, build(c.revealValues), caseNow());
    if (saveCase(c, from)) message(tr("case.result_saved", {{"title", caseTitle(c)}}));
  });
}

void chooseCaseFor(const std::string& what, std::function<void(const std::string& id)> then) {
  std::vector<std::pair<std::string, std::function<void()>>> opts;
  opts.push_back({tr("case.new"), [then] { then(""); }});
  auto list = caseStore().list();
  std::size_t shown = 0;
  for (const auto& s : list) {
    if (!s.readable) continue;
    if (++shown > 4) break;
    std::string id = s.id;
    opts.push_back({s.title.empty() ? tr("case.untitled") : s.title, [then, id] { then(id); }});
  }
  choose(what, std::move(opts));
}

}  // namespace faina::ui
