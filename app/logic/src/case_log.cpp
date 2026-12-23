// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/case_log.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <map>
#include <random>
#include <set>

#include "faina/findings.hpp"
#include "faina/text.hpp"
#include "faina/tls.hpp"
#include "faina/version.hpp"

namespace faina::app {

namespace {

const char* kDir = "cases";
const char* kExports = "exports";

std::string str(const ojson& o, const char* key) {
  auto it = o.find(key);
  return it != o.end() && it->is_string() ? it->get<std::string>() : std::string();
}

// Optional string field: absent and null are "", anything else but a string is invalid.
bool optString(const ojson& o, const char* key, std::string& out, std::size_t maxBytes) {
  auto it = o.find(key);
  if (it == o.end() || it->is_null()) return true;
  if (!it->is_string()) return false;
  out = sanitizeForDisplay(it->get<std::string>(), maxBytes);
  return true;
}

bool isReportV1(const ojson& r) {
  if (!r.is_object() || str(r, "schema") != "faina.report") return false;
  auto v = r.find("schema_version");
  return v != r.end() && v->is_number_integer() && v->get<std::int64_t>() == kReportSchemaVersion;
}

CaseLoad fail(const std::string& id, Params p = {}) {
  CaseLoad l;
  l.error = Message{id, std::move(p)};
  return l;
}

CaseLoad invalid(const std::string& field) { return fail("error.case_invalid", {{"field", field}}); }

ojson timeJson(const std::string& t) { return t.empty() ? ojson(nullptr) : ojson(t); }

// Migration from a bare report (0.1's reports/ folder): a case with that one report.
CaseLoad fromBareReport(const ojson& j) {
  if (!isReportV1(j)) {
    auto v = j.find("schema_version");
    std::string ver = v != j.end() && v->is_number_integer() ? std::to_string(v->get<std::int64_t>()) : "?";
    return fail("error.report_version", {{"version", ver}});
  }
  Case c;
  CaseReport r;
  r.id = "r1";
  r.report = j;
  r.addedAt = r.startedAt();
  c.createdAt = c.updatedAt = r.addedAt;
  c.reports.push_back(std::move(r));
  CaseLoad l;
  l.value = std::move(c);
  l.fromVersion = 0;
  l.migrated = true;
  return l;
}

CaseLoad fromV1(const ojson& j) {
  Case c;
  c.id = str(j, "id");
  if (!validCaseId(c.id)) return invalid("id");
  if (!optString(j, "title", c.title, kMaxCaseTitleBytes)) return invalid("title");
  if (!optString(j, "created_at", c.createdAt, 32)) return invalid("created_at");
  if (!optString(j, "updated_at", c.updatedAt, 32)) return invalid("updated_at");
  auto priv = j.find("privacy");
  if (priv != j.end()) {
    if (!priv->is_object()) return invalid("privacy");
    auto rv = priv->find("reveal_values");
    if (rv != priv->end()) {
      if (!rv->is_boolean()) return invalid("reveal_values");
      c.revealValues = rv->get<bool>();
    }
  }
  auto reps = j.find("reports");
  if (reps == j.end() || !reps->is_array() || reps->size() > kMaxCaseReports) return invalid("reports");
  for (const auto& o : *reps) {
    if (!o.is_object()) return invalid("reports");
    CaseReport r;
    r.id = sanitizeForDisplay(str(o, "id"), 16);
    if (r.id.empty()) return invalid("reports.id");
    if (!optString(o, "added_at", r.addedAt, 32)) return invalid("reports.added_at");
    auto rep = o.find("report");
    if (rep == o.end() || !isReportV1(*rep)) return invalid("reports.report");
    r.report = *rep;
    c.reports.push_back(std::move(r));
  }
  auto finds = j.find("findings");
  if (finds != j.end()) {
    if (!finds->is_array()) return invalid("findings");
    for (const auto& o : *finds) {
      if (!o.is_object()) return invalid("findings");
      CaseFinding f;
      f.id = sanitizeForDisplay(str(o, "id"), 64);
      f.target = sanitizeForDisplay(str(o, "target"), 64);
      auto st = findingStatusFromId(str(o, "status"));
      if (f.id.empty() || !st) return invalid("findings.status");
      f.status = *st;
      if (!optString(o, "note", f.note, kMaxCaseNoteBytes)) return invalid("findings.note");
      if (!optString(o, "updated_at", f.updatedAt, 32)) return invalid("findings.updated_at");
      c.findings.push_back(std::move(f));
    }
  }
  auto notes = j.find("notes");
  if (notes != j.end()) {
    if (!notes->is_array() || notes->size() > kMaxCaseNotes) return invalid("notes");
    for (const auto& o : *notes) {
      CaseNote n;
      if (!o.is_object() || !o.contains("text") || !o["text"].is_string()) return invalid("notes.text");
      n.text = cleanUserText(o["text"].get<std::string>(), kMaxCaseNoteBytes);
      if (!optString(o, "at", n.at, 32)) return invalid("notes.at");
      c.notes.push_back(std::move(n));
    }
  }
  auto insp = j.find("inspections");
  if (insp != j.end()) {
    if (!insp->is_array() || insp->size() > kMaxCaseInspections) return invalid("inspections");
    for (const auto& o : *insp) {
      if (!o.is_object()) return invalid("inspections");
      CaseInspection i;
      i.tool = sanitizeForDisplay(str(o, "tool"), 16);
      if (i.tool.empty() || !o.contains("data") || !o["data"].is_object()) return invalid("inspections.data");
      if (!optString(o, "at", i.at, 32)) return invalid("inspections.at");
      i.data = o["data"];
      c.inspections.push_back(std::move(i));
    }
  }
  CaseLoad l;
  l.value = std::move(c);
  l.fromVersion = 1;
  return l;
}

// Older case versions upgrade one step at a time, each step on the JSON document:
//   (none yet: version 1 is the first; a bare report is handled above)
using Migration = bool (*)(ojson&);
const std::map<int, Migration>& migrations() {
  static const std::map<int, Migration> m;
  return m;
}

std::string severityOf(const ojson& f) { return str(f, "severity"); }

const ojson* latestReport(const Case& c) { return c.reports.empty() ? nullptr : &c.reports.back().report; }

}  // namespace

// ---- statuses ---------------------------------------------------------------------------------

const char* findingStatusId(FindingStatus s) {
  switch (s) {
    case FindingStatus::Open:
      return "open";
    case FindingStatus::Fixed:
      return "fixed";
    case FindingStatus::Accepted:
      return "accepted";
    case FindingStatus::FalsePositive:
      break;
  }
  return "false_positive";
}

std::optional<FindingStatus> findingStatusFromId(const std::string& id) {
  for (FindingStatus s : allFindingStatuses())
    if (id == findingStatusId(s)) return s;
  return std::nullopt;
}

const std::vector<FindingStatus>& allFindingStatuses() {
  static const std::vector<FindingStatus> all = {FindingStatus::Open, FindingStatus::Fixed, FindingStatus::Accepted,
                                                 FindingStatus::FalsePositive};
  return all;
}

// ---- reports in a case ------------------------------------------------------------------------

ScanView CaseReport::view() const {
  auto v = scanViewFromJson(report.dump(-1, ' ', false, ojson::error_handler_t::replace));
  return v ? v.value() : ScanView{};
}

std::string CaseReport::startedAt() const { return sanitizeForDisplay(str(report, "started_at"), 32); }

bool CaseReport::cancelled() const {
  auto it = report.find("cancelled");
  return it != report.end() && it->is_boolean() && it->get<bool>();
}

const CaseFinding* Case::finding(const std::string& fid, const std::string& target) const {
  for (const auto& f : findings)
    if (f.id == fid && f.target == target) return &f;
  return nullptr;
}

FindingStatus Case::statusOf(const std::string& fid, const std::string& target) const {
  const CaseFinding* f = finding(fid, target);
  return f ? f->status : FindingStatus::Open;
}

void Case::setStatus(const std::string& fid, const std::string& target, FindingStatus s, const std::string& at) {
  for (auto& f : findings)
    if (f.id == fid && f.target == target) {
      f.status = s;
      f.updatedAt = at;
      return;
    }
  findings.push_back(CaseFinding{fid, target, s, {}, at});
}

bool Case::addReport(const std::string& reportJson, const std::string& at) {
  if (reports.size() >= kMaxCaseReports) return false;
  ojson r = ojson::parse(reportJson, nullptr, false);
  if (r.is_discarded() || !isReportV1(r)) return false;
  int next = 1;
  for (const auto& x : reports) {
    unsigned long n = 0;
    if (x.id.size() > 1 && x.id[0] == 'r' && parseUint(x.id.substr(1), 1000000, n)) next = std::max(next, static_cast<int>(n) + 1);
  }
  reports.push_back(CaseReport{"r" + std::to_string(next), at, std::move(r)});
  updatedAt = at;
  return true;
}

bool Case::addNote(const std::string& text, const std::string& at) {
  std::string t = cleanUserText(text, kMaxCaseNoteBytes);
  if (t.empty() || notes.size() >= kMaxCaseNotes) return false;
  notes.push_back(CaseNote{at, t});
  updatedAt = at;
  return true;
}

bool Case::addInspection(const std::string& tool, ojson data, const std::string& at) {
  if (!data.is_object() || tool.empty()) return false;
  if (inspections.size() >= kMaxCaseInspections) inspections.erase(inspections.begin());
  inspections.push_back(CaseInspection{tool, at, std::move(data)});
  updatedAt = at;
  return true;
}

std::vector<CaseFindingRow> caseFindingRows(const Case& c) {
  std::vector<CaseFindingRow> rows;
  auto add = [&](const ojson& f, bool latest) {
    CaseFindingRow r;
    r.id = sanitizeForDisplay(str(f, "id"), 64);
    r.target = sanitizeForDisplay(str(f, "target"), 64);
    if (r.id.empty()) return;
    for (const auto& x : rows)
      if (x.id == r.id && x.target == r.target) return;
    const FindingInfo* info = findFindingInfo(r.id);
    r.severity = info ? info->severity : Severity::Info;
    std::string sev = severityOf(f);
    for (Severity s : {Severity::Info, Severity::Low, Severity::Medium, Severity::High})
      if (sev == severityId(s)) r.severity = s;
    r.lesson = info ? info->lesson : sanitizeForDisplay(str(f, "lesson"), 64);
    auto p = f.find("params");
    if (p != f.end() && p->is_object())
      for (auto it = p->begin(); it != p->end(); ++it)
        if (it.value().is_string()) r.params.push_back({it.key(), sanitizeForDisplay(it.value().get<std::string>(), 256)});
    r.status = c.statusOf(r.id, r.target);
    r.inLatest = latest;
    rows.push_back(std::move(r));
  };
  auto findingsOf = [](const ojson& rep) -> const ojson* {
    auto it = rep.find("findings");
    return it != rep.end() && it->is_array() ? &*it : nullptr;
  };
  if (const ojson* latest = latestReport(c)) {
    if (const ojson* fs = findingsOf(*latest))
      for (const auto& f : *fs) add(f, true);
  }
  // Findings that the latest report no longer shows but that the user followed.
  for (auto r = c.reports.rbegin(); r != c.reports.rend(); ++r) {
    if (const ojson* fs = findingsOf(r->report))
      for (const auto& f : *fs)
        if (c.finding(str(f, "id"), str(f, "target"))) add(f, false);
  }
  std::stable_sort(rows.begin(), rows.end(), [](const CaseFindingRow& a, const CaseFindingRow& b) {
    if (a.inLatest != b.inLatest) return a.inLatest;
    return static_cast<int>(a.severity) > static_cast<int>(b.severity);
  });
  return rows;
}

// ---- masking ----------------------------------------------------------------------------------

ojson maskValue(const std::string& value, bool reveal) {
  if (reveal) return ojson(value);
  // Only the length is kept: even a prefix of a name can say who someone is.
  return ojson{{"masked", true}, {"length", value.size()}};
}

std::string maskedText(const ojson& v, bool* masked, std::size_t* length) {
  if (masked) *masked = false;
  if (v.is_string()) {
    if (length) *length = v.get_ref<const std::string&>().size();
    return sanitizeForDisplay(v.get<std::string>(), 512);
  }
  if (masked) *masked = true;
  if (length) {
    *length = 0;
    if (v.is_object() && v.contains("length") && v["length"].is_number_unsigned()) *length = v["length"].get<std::size_t>();
  }
  return {};
}

// ---- JSON -------------------------------------------------------------------------------------

std::string caseToJson(const Case& c) {
  ojson j;
  j["schema"] = "faina.case";
  j["schema_version"] = kCaseSchemaVersion;
  j["tool"] = {{"name", "faina"}, {"version", version()}};
  j["id"] = c.id;
  j["title"] = c.title;
  j["created_at"] = timeJson(c.createdAt);
  j["updated_at"] = timeJson(c.updatedAt);
  j["privacy"] = {{"reveal_values", c.revealValues}, {"stored", "plain_json_on_sd"}};
  ojson reps = ojson::array();
  for (const auto& r : c.reports) reps.push_back({{"id", r.id}, {"added_at", timeJson(r.addedAt)}, {"report", r.report}});
  j["reports"] = reps;
  ojson finds = ojson::array();
  for (const auto& f : c.findings)
    finds.push_back({{"id", f.id}, {"target", f.target}, {"status", findingStatusId(f.status)}, {"note", f.note},
                     {"updated_at", timeJson(f.updatedAt)}});
  j["findings"] = finds;
  ojson notes = ojson::array();
  for (const auto& n : c.notes) notes.push_back({{"at", timeJson(n.at)}, {"text", n.text}});
  j["notes"] = notes;
  ojson insp = ojson::array();
  for (const auto& i : c.inspections) insp.push_back({{"tool", i.tool}, {"at", timeJson(i.at)}, {"data", i.data}});
  j["inspections"] = insp;
  return j.dump(1, ' ', true, ojson::error_handler_t::replace) + "\n";
}

CaseLoad caseFromJson(const std::string& text) {
  if (text.size() > kMaxCaseBytes) return fail("error.case_too_large");
  ojson j = ojson::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return fail("error.case_json");
  std::string schema = str(j, "schema");
  if (schema == "faina.report") return fromBareReport(j);
  if (schema != "faina.case") return invalid("schema");
  auto v = j.find("schema_version");
  if (v == j.end() || !v->is_number_integer()) return invalid("schema_version");
  std::int64_t ver = v->get<std::int64_t>();
  if (ver > kCaseSchemaVersion) return fail("error.case_newer", {{"version", std::to_string(ver)}});
  if (ver < 1) return invalid("schema_version");
  int from = static_cast<int>(ver);
  for (int step = from; step < kCaseSchemaVersion; ++step) {
    auto m = migrations().find(step);
    if (m == migrations().end() || !m->second(j)) return fail("error.case_migration", {{"version", std::to_string(step)}});
  }
  CaseLoad l = fromV1(j);
  if (l.value) {
    l.fromVersion = from;
    l.migrated = from != kCaseSchemaVersion;
  }
  return l;
}

// ---- helpers ----------------------------------------------------------------------------------

std::string caseTime(std::int64_t unixTime, bool plausible) {
  if (!plausible) return {};
  std::time_t t = static_cast<std::time_t>(unixTime);
  std::tm tm{};
  gmtime_r(&t, &tm);
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
  return buf;
}

std::string newCaseId(const std::function<bool(std::uint8_t*, std::size_t)>& random) {
  std::uint8_t b[8] = {};
  if (!random || !random(b, sizeof b)) {
    std::random_device rd;
    for (auto& x : b) x = static_cast<std::uint8_t>(rd());
  }
  static const char* hex = "0123456789abcdef";
  std::string id;
  for (auto x : b) {
    id += hex[x >> 4];
    id += hex[x & 15];
  }
  return id;
}

bool validCaseId(const std::string& id) {
  if (id.size() != 16) return false;
  for (char ch : id)
    if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) return false;
  return true;
}

std::string cleanUserText(const std::string& text, std::size_t maxBytes) {
  std::string t = trim(text);
  return trim(sanitizeForDisplay(t, maxBytes));
}

// ---- store ------------------------------------------------------------------------------------

CaseStore::CaseStore(std::string dataDir) : dataDir_(std::move(dataDir)) {}

std::string CaseStore::dir() const { return joinPath(dataDir_, kDir); }

std::string CaseStore::pathOf(const std::string& id) const { return joinPath(dir(), id + ".json"); }

namespace {
bool caseFileName(const std::string& name, std::string& id) {
  if (name.size() != 16 + 5 || name.compare(16, 5, ".json") != 0) return false;
  id = name.substr(0, 16);
  return validCaseId(id);
}
}  // namespace

std::vector<CaseSummary> CaseStore::list() const {
  std::vector<CaseSummary> out;
  std::set<std::string> ids;
  for (const auto& name : listFiles(dir())) {
    std::string id;
    // A case whose main file is gone but whose .bak/.tmp survived still counts.
    std::string base = name;
    for (const char* sfx : {".bak", ".tmp"}) {
      std::string s = sfx;
      if (base.size() > s.size() && base.compare(base.size() - s.size(), s.size(), s) == 0) base.resize(base.size() - s.size());
    }
    if (caseFileName(base, id)) ids.insert(id);
  }
  for (const auto& id : ids) {
    CaseSummary s;
    s.id = id;
    CaseLoad l = load(id, &s.from);
    if (!l.value) {
      s.readable = false;
      s.error = l.error;
    } else {
      s.title = l.value->title;
      s.updatedAt = l.value->updatedAt;
      s.reports = l.value->reports.size();
      for (const auto& r : caseFindingRows(*l.value))
        if (r.status == FindingStatus::Open && r.inLatest) ++s.open;
    }
    out.push_back(std::move(s));
  }
  std::stable_sort(out.begin(), out.end(), [](const CaseSummary& a, const CaseSummary& b) { return a.updatedAt > b.updatedAt; });
  return out;
}

CaseLoad CaseStore::load(const std::string& id, Recovered* from) const {
  if (!validCaseId(id)) return invalid("id");
  CaseLoad first;
  bool any = false;
  auto text = readWithRecovery(
      pathOf(id),
      [&](const std::string& t) {
        CaseLoad l = caseFromJson(t);
        if (!any) {
          first = l;
          any = true;
        }
        // A file from a newer Faina wins over older siblings: never fall back from it.
        if (first.error.id == "error.case_newer") return false;
        return l.value.has_value() && l.value->id == id;
      },
      from);
  if (first.error.id == "error.case_newer") {
    if (from) *from = Recovered::None;
    return first;
  }
  if (!text) {
    if (any && !first.value) return first;  // the main file's own error (e.g. newer version)
    if (!any) return fail("error.case_missing");
    return invalid("id");
  }
  return caseFromJson(*text);
}

bool CaseStore::save(const Case& c, int migratedFrom) {
  if (!validCaseId(c.id)) return false;
  std::string path = pathOf(c.id);
  if (migratedFrom != kCaseSchemaVersion) {
    std::string orig = path + ".v" + std::to_string(migratedFrom) + ".orig";
    if (!readFile(orig, kMaxCaseBytes)) {
      if (auto old = readFile(path, kMaxCaseBytes)) {
        if (!writeFileAtomic(orig, *old)) return false;
      }
    }
  }
  std::string text = caseToJson(c);
  if (text.size() > kMaxCaseBytes) return false;
  return writeFileAtomic(path, text);
}

bool CaseStore::remove(const std::string& id) {
  if (!validCaseId(id)) return false;
  std::string path = pathOf(id);
  removeWithSiblings(path);
  for (const auto& name : listFiles(dir()))
    if (name.rfind(id + ".json.v", 0) == 0) removeWithSiblings(joinPath(dir(), name));
  removeWithSiblings(joinPath(joinPath(dataDir_, kExports), "case-" + id + ".json"));
  removeWithSiblings(joinPath(joinPath(dataDir_, kExports), "case-" + id + ".html"));
  return !readFile(path) && !readFile(path + ".bak") && !readFile(path + ".tmp");
}

// Every case and every export; the trust ledger kept in the same folder stays (it has
// its own "stop following" and is removed by "Delete all data").
bool CaseStore::removeAll() {
  bool ok = true;
  for (const auto& name : listFiles(dir())) {
    std::string id;
    std::string base = name.substr(0, std::min<std::size_t>(name.size(), 21));
    if (caseFileName(base, id)) {
      std::remove(joinPath(dir(), name).c_str());
      ok = !readFile(joinPath(dir(), name)) && ok;
    }
  }
  return removeTree(joinPath(dataDir_, kExports)) && ok;
}

std::size_t CaseStore::count() const { return list().size(); }

std::vector<std::string> CaseStore::legacyReports() const {
  std::vector<std::string> out;
  std::string dirp = joinPath(dataDir_, "reports");
  for (const auto& name : listFiles(dirp))
    if (name.rfind("scan-", 0) == 0 && name.size() > 5 && name.compare(name.size() - 5, 5, ".json") == 0)
      out.push_back(joinPath(dirp, name));
  return out;
}

std::vector<std::string> CaseStore::exportCase(const Case& c,
                                               const std::function<std::string(const std::string&, const Params&)>& tr) const {
  std::vector<std::string> written;
  if (!validCaseId(c.id)) return written;
  std::string base = joinPath(joinPath(dataDir_, kExports), "case-" + c.id);
  // The export is the case as saved: masked values stay masked.
  if (writeFileAtomic(base + ".json", caseToJson(c))) written.push_back(base + ".json");
  if (writeFileAtomic(base + ".html", caseToHtml(c, tr))) written.push_back(base + ".html");
  return written;
}

// ---- HTML -------------------------------------------------------------------------------------

std::string htmlEscape(const std::string& s) {
  std::string out;
  out.reserve(s.size() + 16);
  for (char ch : s) {
    switch (ch) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += ch;
    }
  }
  return out;
}

namespace {

// Masked values are rendered as a placeholder; everything else is escaped text.
void inspectionHtml(const ojson& v, const std::function<std::string(const std::string&, const Params&)>& tr, std::string& out,
                    int depth) {
  if (depth > 8) return;
  bool masked = false;
  std::size_t len = 0;
  if (v.is_object() && v.contains("masked")) {
    maskedText(v, &masked, &len);
    out += "<em>" + htmlEscape(tr("case.masked", {{"length", std::to_string(len)}})) + "</em>";
    return;
  }
  if (v.is_object()) {
    out += "<dl>";
    for (auto it = v.begin(); it != v.end(); ++it) {
      out += "<dt>" + htmlEscape(sanitizeForDisplay(it.key(), 64)) + "</dt><dd>";
      inspectionHtml(it.value(), tr, out, depth + 1);
      out += "</dd>";
    }
    out += "</dl>";
  } else if (v.is_array()) {
    out += "<ul>";
    for (const auto& x : v) {
      out += "<li>";
      inspectionHtml(x, tr, out, depth + 1);
      out += "</li>";
    }
    out += "</ul>";
  } else if (v.is_string()) {
    out += htmlEscape(sanitizeForDisplay(v.get<std::string>(), 512));
  } else {
    out += htmlEscape(v.dump(-1, ' ', true, ojson::error_handler_t::replace));
  }
}

std::string hostLabel(const ScanViewHost& h) {
  std::string s = h.address.str();
  if (!h.names.empty()) s += " (" + *h.names.begin() + ")";
  return s;
}

}  // namespace

std::string caseToHtml(const Case& c, const std::function<std::string(const std::string&, const Params&)>& tr) {
  auto t = [&](const std::string& k, const Params& p = {}) { return htmlEscape(tr(k, p)); };
  auto e = [](const std::string& s) { return htmlEscape(sanitizeForDisplay(s, 1024)); };
  std::string title = c.title.empty() ? tr("case.untitled", {}) : c.title;
  std::string h;
  h += "<!doctype html>\n<html><head><meta charset=\"utf-8\">\n";
  h += "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; style-src 'unsafe-inline'\">\n";
  h += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n";
  h += "<title>" + e(title) + "</title>\n";
  h += "<style>body{font-family:sans-serif;max-width:60em;margin:2em auto;padding:0 1em;line-height:1.4}"
       "table{border-collapse:collapse;width:100%}td,th{border:1px solid #999;padding:.3em;text-align:left;vertical-align:top}"
       ".note{background:#fff3cd;padding:.5em}code{word-break:break-all}</style>\n</head><body>\n";
  h += "<h1>" + e(title) + "</h1>\n";
  h += "<p>" + t("case.html.made_by", {{"version", version()}}) + "</p>\n";
  h += "<p class=\"note\">" + t("case.privacy_notice") + "</p>\n";

  h += "<h2>" + t("case.html.reports") + "</h2>\n<table><tr><th>#</th><th>" + t("case.html.started") + "</th><th>" +
       t("case.html.network") + "</th><th>" + t("case.html.hosts") + "</th><th>" + t("case.html.complete") + "</th></tr>\n";
  for (const auto& r : c.reports) {
    ScanView v = r.view();
    h += "<tr><td>" + e(r.id) + "</td><td>" + e(r.startedAt().empty() ? tr("case.no_time", {}) : r.startedAt()) + "</td><td>" +
         e(v.network) + "</td><td>" + std::to_string(v.hosts.size()) + "</td><td>" +
         t(v.cancelled ? "case.html.no" : "case.html.yes") + "</td></tr>\n";
  }
  h += "</table>\n";

  if (c.reports.size() >= 2) {
    ScanView a = c.reports[c.reports.size() - 2].view(), b = c.reports.back().view();
    ScanDiff d = compareScans(a, b);
    h += "<h2>" + t("case.html.compare", {{"before", c.reports[c.reports.size() - 2].id}, {"after", c.reports.back().id}}) +
         "</h2>\n<ul>\n";
    for (auto k : d.added) h += "<li>" + t("case.compare.added", {{"host", hostLabel(b.hosts[k])}}) + "</li>\n";
    for (auto i : d.missing) h += "<li>" + t("case.compare.missing", {{"host", hostLabel(a.hosts[i])}}) + "</li>\n";
    for (const auto& m : d.matched) {
      if (m.unchanged()) continue;
      std::string host = hostLabel(b.hosts[m.after]);
      if (m.addressChanged)
        h += "<li>" + t("case.compare.moved", {{"before", a.hosts[m.before].address.str()}, {"host", host}}) + "</li>\n";
      for (const auto& p : m.opened)
        h += "<li>" + t(p.proven ? "case.compare.opened" : "case.compare.opened_maybe", {{"host", host}, {"port", std::to_string(p.port)}}) +
             "</li>\n";
      for (const auto& p : m.closed)
        h += "<li>" + t(p.proven ? "case.compare.closed" : "case.compare.not_seen", {{"host", host}, {"port", std::to_string(p.port)}}) +
             "</li>\n";
      for (const auto& ch : m.changed)
        h += "<li>" + t("case.compare.changed", {{"host", host}, {"port", std::to_string(ch.port)},
                                                 {"before", ch.before.product + " " + ch.before.version},
                                                 {"after", ch.after.product + " " + ch.after.version}}) +
             "</li>\n";
      if (m.confidence != Confidence::High)
        h += "<li>" + t("case.compare.uncertain", {{"host", host}, {"basis", tr("case.basis." + std::string(matchBasisId(m.basis)), {})}}) +
             "</li>\n";
    }
    if (d.empty()) h += "<li>" + t("case.compare.nothing") + "</li>\n";
    h += "</ul>\n";
    for (const auto& n : d.notes) h += "<p>" + t(n.id, n.params) + "</p>\n";
  }

  h += "<h2>" + t("case.html.findings") + "</h2>\n<table><tr><th>" + t("case.html.finding") + "</th><th>" + t("case.html.target") +
       "</th><th>" + t("case.html.severity") + "</th><th>" + t("case.html.status") + "</th><th>" + t("case.html.note") + "</th></tr>\n";
  for (const auto& r : caseFindingRows(c)) {
    const CaseFinding* f = c.finding(r.id, r.target);
    h += "<tr><td>" + t("finding." + r.id + ".title", r.params) + "<br><code>" + e(r.id) + "</code></td><td>" + e(r.target) +
         "</td><td>" + t(std::string("common.severity.") + severityId(r.severity)) + "</td><td>" +
         t(std::string("case.status.") + findingStatusId(r.status)) + (r.inLatest ? "" : " (" + t("case.not_in_latest") + ")") +
         "</td><td>" + e(f ? f->note : "") + "</td></tr>\n";
  }
  h += "</table>\n";

  h += "<h2>" + t("case.html.notes") + "</h2>\n";
  if (c.notes.empty()) h += "<p>" + t("case.html.none") + "</p>\n";
  for (const auto& n : c.notes)
    h += "<p><strong>" + e(n.at.empty() ? tr("case.no_time", {}) : n.at) + "</strong><br>" + e(n.text) + "</p>\n";

  if (!c.inspections.empty()) {
    h += "<h2>" + t("case.html.inspections") + "</h2>\n";
    for (const auto& i : c.inspections) {
      h += "<h3>" + t("case.tool." + i.tool) + " &middot; " + e(i.at.empty() ? tr("case.no_time", {}) : i.at) + "</h3>\n";
      inspectionHtml(i.data, tr, h, 0);
    }
  }
  h += "</body></html>\n";
  return h;
}

}  // namespace faina::app
