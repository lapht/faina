// SPDX-License-Identifier: GPL-3.0-or-later
// Scan comparison (#29) and the case log: matching across address changes, incomplete
// and cancelled scans, the case format with migration and recovery, HTML escaping.
// Addresses are from the documentation ranges (RFC 5737).
#include <gtest/gtest.h>

#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "faina/app/case_log.hpp"
#include "faina/compare.hpp"
#include "faina/findings.hpp"

namespace fs = std::filesystem;
using namespace faina;
using namespace faina::app;

namespace {

Ipv4 ip(const char* s) { return *Ipv4::parse(s); }

struct HostSpec {
  const char* address;
  std::vector<std::string> names;
  std::vector<std::pair<std::uint16_t, std::string>> ports;  // port, product
  std::string ssdp;
};

Report makeReport(const std::vector<HostSpec>& hosts, bool cancelled = false, bool ports = true) {
  Report r;
  r.meta.command = ports ? "scan" : "discover";
  r.meta.platform = "linux";
  r.meta.startedAt = 1767225600;  // 2026-01-01
  r.cancelled = cancelled;
  DiscoveryReport d;
  d.network = *Cidr::parse("192.0.2.0/24");
  for (const auto& h : hosts) {
    DiscoveredHost dh;
    dh.address = ip(h.address);
    dh.methods = {"icmp"};
    dh.names.insert(h.names.begin(), h.names.end());
    dh.ssdpServer = h.ssdp;
    d.hosts.push_back(dh);
    for (const auto& p : h.ports) {
      r.ports.push_back(PortResult{dh.address, p.first, TcpState::Open, 3});
      ServiceInfo s;
      s.address = dh.address;
      s.port = p.first;
      s.service = p.first == 23 ? "telnet" : "http";
      s.product = p.second;
      r.services.push_back(s);
      if (p.first == 23) r.findings.push_back(makeFinding("telnet_open", {{"port", "23"}}, dh.address.str() + ":23"));
    }
  }
  r.discovery = d;
  r.portsProbed = ports ? hosts.size() * 30 : 0;
  if (!ports) {
    r.ports.clear();
    r.services.clear();
    r.findings.clear();
  }
  return r;
}

ScanView view(const Report& r) {
  auto v = scanViewFromJson(exportJson(r));
  EXPECT_TRUE(v) << (v ? "" : v.error().id);
  return v ? v.value() : ScanView{};
}

const HostDiff* matchFor(const ScanDiff& d, const ScanView& after, const char* address) {
  for (const auto& m : d.matched)
    if (after.hosts[m.after].address == ip(address)) return &m;
  return nullptr;
}

struct TempDir {
  std::string path;
  TempDir() {
    path = (fs::temp_directory_path() / ("faina-case-" + std::to_string(::getpid()) + "-" +
                                         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
               .string();
    fs::create_directories(path);
  }
  ~TempDir() { fs::remove_all(path); }
};

std::string slurp(const std::string& p) {
  std::ifstream in(p, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

std::string echoTr(const std::string& key, const Params& p) {
  std::string s = key;
  for (const auto& kv : p) s += " " + kv.first + "=" + kv.second;
  return s;
}

Case newCase(const std::string& id = "0123456789abcdef") {
  Case c;
  c.id = id;
  c.title = "Home";
  return c;
}

}  // namespace

// ---- comparison -------------------------------------------------------------------------------

TEST(Compare, ViewFromJsonMatchesViewFromReport) {
  Report r = makeReport({{"192.0.2.10", {"nas.local"}, {{80, "nginx"}, {23, ""}}, ""}});
  ScanView a = scanViewFromReport(r), b = view(r);
  ASSERT_EQ(a.hosts.size(), 1u);
  ASSERT_EQ(b.hosts.size(), 1u);
  EXPECT_EQ(a.hosts[0].ports.size(), b.hosts[0].ports.size());
  EXPECT_EQ(a.hosts[0].findings, b.hosts[0].findings);
  EXPECT_EQ(b.hosts[0].names.count("nas.local"), 1u);
  EXPECT_TRUE(b.portsScanned);
}

TEST(Compare, RejectsOtherDocuments) {
  EXPECT_EQ(scanViewFromJson("not json").error().id, "error.report_json");
  EXPECT_EQ(scanViewFromJson("{\"schema\":\"faina.case\"}").error().id, "error.report_schema");
  auto v = scanViewFromJson("{\"schema\":\"faina.report\",\"schema_version\":9}");
  EXPECT_EQ(v.error().id, "error.report_version");
  EXPECT_EQ(paramValue(v.error().params, "version"), "9");
}

TEST(Compare, NewMissingOpenedClosedChanged) {
  ScanView a = view(makeReport({{"192.0.2.1", {}, {{80, "lighttpd 1.4"}}, ""}, {"192.0.2.20", {}, {{80, ""}}, ""}}));
  ScanView b = view(makeReport({{"192.0.2.1", {}, {{80, "lighttpd 1.5"}, {23, ""}}, ""}, {"192.0.2.30", {}, {}, ""}}));
  ScanDiff d = compareScans(a, b);
  ASSERT_EQ(d.added.size(), 1u);
  EXPECT_EQ(b.hosts[d.added[0]].address, ip("192.0.2.30"));
  ASSERT_EQ(d.missing.size(), 1u);
  EXPECT_EQ(a.hosts[d.missing[0]].address, ip("192.0.2.20"));
  const HostDiff* m = matchFor(d, b, "192.0.2.1");
  ASSERT_TRUE(m);
  EXPECT_EQ(m->basis, MatchBasis::Address);
  EXPECT_EQ(m->confidence, Confidence::Medium);  // only the address says it is the same device
  ASSERT_EQ(m->opened.size(), 1u);
  EXPECT_EQ(m->opened[0].port, 23);
  EXPECT_TRUE(m->opened[0].proven);
  ASSERT_EQ(m->changed.size(), 1u);
  EXPECT_EQ(m->changed[0].before.product, "lighttpd 1.4");
  EXPECT_EQ(m->changed[0].after.product, "lighttpd 1.5");
  ASSERT_EQ(m->findingsNew.size(), 1u);
  EXPECT_EQ(m->findingsNew[0].first, "telnet_open");
  bool meaning = false;
  for (const auto& n : d.notes) meaning |= n.id == "note.compare_missing_meaning";
  EXPECT_TRUE(meaning);
  EXPECT_FALSE(d.empty());
}

TEST(Compare, AddressChangeFollowsTheName) {
  // DHCP gave the printer a new address and gave its old one to a phone.
  ScanView a = view(makeReport({{"192.0.2.10", {"printer.local"}, {{631, ""}}, ""}}));
  ScanView b = view(makeReport({{"192.0.2.10", {"phone.local"}, {}, ""}, {"192.0.2.44", {"printer.local"}, {{631, ""}}, ""}}));
  ScanDiff d = compareScans(a, b);
  const HostDiff* m = matchFor(d, b, "192.0.2.44");
  ASSERT_TRUE(m);
  EXPECT_EQ(m->basis, MatchBasis::Name);
  EXPECT_EQ(m->confidence, Confidence::High);
  EXPECT_TRUE(m->addressChanged);
  EXPECT_TRUE(m->opened.empty());
  EXPECT_TRUE(m->closed.empty());
  ASSERT_EQ(d.added.size(), 1u);  // the phone, not "the printer lost its ports"
  EXPECT_EQ(b.hosts[d.added[0]].address, ip("192.0.2.10"));
  EXPECT_TRUE(d.missing.empty());
}

TEST(Compare, SameAddressDifferentNamesIsNotTheSameDevice) {
  ScanView a = view(makeReport({{"192.0.2.10", {"laptop.local"}, {{22, ""}}, ""}}));
  ScanView b = view(makeReport({{"192.0.2.10", {"tv.local"}, {{8008, ""}}, ""}}));
  ScanDiff d = compareScans(a, b);
  EXPECT_TRUE(d.matched.empty());
  EXPECT_EQ(d.added.size(), 1u);
  EXPECT_EQ(d.missing.size(), 1u);
}

TEST(Compare, ProfileGuessAcrossAddressesIsLowConfidence) {
  ScanView a = view(makeReport({{"192.0.2.10", {}, {{80, ""}}, "Linux UPnP/1.0 Router/2"}}));
  ScanView b = view(makeReport({{"192.0.2.11", {}, {{80, ""}}, "Linux UPnP/1.0 Router/2"}}));
  ScanDiff d = compareScans(a, b);
  ASSERT_EQ(d.matched.size(), 1u);
  EXPECT_EQ(d.matched[0].basis, MatchBasis::Profile);
  EXPECT_EQ(d.matched[0].confidence, Confidence::Low);
  EXPECT_TRUE(d.matched[0].addressChanged);
  EXPECT_EQ(d.uncertainMatches(), 1u);
  bool said = false;
  for (const auto& n : d.notes) said |= n.id == "note.compare_uncertain";
  EXPECT_TRUE(said);
}

TEST(Compare, AmbiguousProfilesAreNotGuessed) {
  // Two identical plugs moved: no way to tell which is which, so no match at all.
  ScanView a = view(makeReport({{"192.0.2.10", {}, {{80, ""}}, ""}, {"192.0.2.11", {}, {{80, ""}}, ""}}));
  ScanView b = view(makeReport({{"192.0.2.50", {}, {{80, ""}}, ""}, {"192.0.2.51", {}, {{80, ""}}, ""}}));
  ScanDiff d = compareScans(a, b);
  EXPECT_TRUE(d.matched.empty());
  EXPECT_EQ(d.added.size(), 2u);
  EXPECT_EQ(d.missing.size(), 2u);
}

TEST(Compare, CancelledAfterScanDoesNotProveClosedPorts) {
  ScanView a = view(makeReport({{"192.0.2.1", {}, {{80, ""}, {443, ""}}, ""}, {"192.0.2.2", {}, {}, ""}}));
  ScanView b = view(makeReport({{"192.0.2.1", {}, {{80, ""}}, ""}}, /*cancelled=*/true));
  ScanDiff d = compareScans(a, b);
  EXPECT_FALSE(d.afterComplete);
  EXPECT_TRUE(d.beforeComplete);
  const HostDiff* m = matchFor(d, b, "192.0.2.1");
  ASSERT_TRUE(m);
  ASSERT_EQ(m->closed.size(), 1u);
  EXPECT_FALSE(m->closed[0].proven);  // "not seen", not "closed"
  EXPECT_EQ(d.missing.size(), 1u);
  bool said = false;
  for (const auto& n : d.notes) said |= n.id == "note.compare_after_incomplete";
  EXPECT_TRUE(said);
}

TEST(Compare, CancelledBeforeScanDoesNotProveOpenedPorts) {
  ScanView a = view(makeReport({{"192.0.2.1", {}, {{80, ""}}, ""}}, /*cancelled=*/true));
  ScanView b = view(makeReport({{"192.0.2.1", {}, {{80, ""}, {22, ""}}, ""}}));
  ScanDiff d = compareScans(a, b);
  ASSERT_EQ(d.matched.size(), 1u);
  ASSERT_EQ(d.matched[0].opened.size(), 1u);
  EXPECT_FALSE(d.matched[0].opened[0].proven);
}

TEST(Compare, DiscoveryOnlyReportsDoNotCompareCompareHostsOnly) {
  ScanView a = view(makeReport({{"192.0.2.1", {}, {{80, ""}}, ""}}));
  ScanView b = view(makeReport({{"192.0.2.1", {}, {{80, ""}}, ""}}, false, /*ports=*/false));
  ScanDiff d = compareScans(a, b);
  EXPECT_FALSE(d.portsCompared);
  ASSERT_EQ(d.matched.size(), 1u);
  EXPECT_TRUE(d.matched[0].closed.empty());  // ports were not scanned: nothing "closed"
  bool said = false;
  for (const auto& n : d.notes) said |= n.id == "note.compare_no_ports";
  EXPECT_TRUE(said);
}

TEST(Compare, IdenticalScansAreEmptyAndJsonIsVersioned) {
  Report r = makeReport({{"192.0.2.1", {"gw.local"}, {{80, ""}}, ""}});
  ScanView a = view(r), b = view(r);
  ScanDiff d = compareScans(a, b);
  EXPECT_TRUE(d.empty());
  ASSERT_EQ(d.matched.size(), 1u);
  EXPECT_EQ(d.matched[0].basis, MatchBasis::AddressAndName);
  auto j = nlohmann::json::parse(scanDiffJson(a, b, d));
  EXPECT_EQ(j["schema"], "faina.compare");
  EXPECT_EQ(j["schema_version"], 1);
  EXPECT_EQ(j["matched"][0]["basis"], "address_and_name");
}

TEST(Compare, HostileReportFieldsAreSanitized) {
  std::string text =
      "{\"schema\":\"faina.report\",\"schema_version\":1,\"cancelled\":\"yes\",\"discovery\":{\"hosts\":["
      "{\"address\":\"192.0.2.9\",\"names\":[\"a\\u001b[31mb\",7]},{\"address\":\"999.1.1.1\"},\"x\"]},"
      "\"ports\":{\"probed\":-4,\"open\":[{\"address\":\"192.0.2.9\",\"port\":70000}]},\"findings\":[{\"target\":\"192.0.2.9:x\"}]}";
  auto v = scanViewFromJson(text);
  ASSERT_TRUE(v);
  ASSERT_EQ(v->hosts.size(), 1u);
  EXPECT_FALSE(v->cancelled);
  EXPECT_TRUE(v->hosts[0].ports.empty());
  ASSERT_EQ(v->hosts[0].names.size(), 1u);
  EXPECT_EQ(v->hosts[0].names.begin()->find('\x1b'), std::string::npos);
}

// ---- case format ------------------------------------------------------------------------------

TEST(Case, RoundTripKeepsEverything) {
  Case c = newCase();
  ASSERT_TRUE(c.addReport(exportJson(makeReport({{"192.0.2.1", {}, {{23, ""}}, ""}})), "2026-01-01T00:00:00Z"));
  c.setStatus("telnet_open", "192.0.2.1:23", FindingStatus::Accepted, "2026-01-02T00:00:00Z");
  ASSERT_TRUE(c.addNote("  Router admin says telnet is needed by the ISP  ", ""));
  ASSERT_TRUE(c.addInspection("privacy", ojson{{"value", maskValue("Luca's phone", false)}}, ""));
  CaseLoad l = caseFromJson(caseToJson(c));
  ASSERT_TRUE(l.value) << l.error.id;
  EXPECT_FALSE(l.migrated);
  EXPECT_EQ(l.value->title, "Home");
  ASSERT_EQ(l.value->reports.size(), 1u);
  EXPECT_EQ(l.value->reports[0].id, "r1");
  EXPECT_EQ(l.value->statusOf("telnet_open", "192.0.2.1:23"), FindingStatus::Accepted);
  ASSERT_EQ(l.value->notes.size(), 1u);
  EXPECT_EQ(l.value->notes[0].text, "Router admin says telnet is needed by the ISP");
  ASSERT_EQ(l.value->inspections.size(), 1u);
  bool masked = false;
  std::size_t len = 0;
  EXPECT_EQ(maskedText(l.value->inspections[0].data["value"], &masked, &len), "");
  EXPECT_TRUE(masked);
  EXPECT_EQ(len, 12u);
  EXPECT_EQ(caseToJson(c).find("Luca"), std::string::npos);  // nothing of a masked value is stored
}

TEST(Case, FindingRowsFollowTheLatestReportAndKeepFixedOnes) {
  Case c = newCase();
  c.addReport(exportJson(makeReport({{"192.0.2.1", {}, {{23, ""}}, ""}})), "");
  c.setStatus("telnet_open", "192.0.2.1:23", FindingStatus::Fixed, "");
  c.addReport(exportJson(makeReport({{"192.0.2.1", {}, {{80, ""}}, ""}})), "");
  auto rows = caseFindingRows(c);
  ASSERT_EQ(rows.size(), 1u);
  EXPECT_EQ(rows[0].id, "telnet_open");
  EXPECT_FALSE(rows[0].inLatest);  // the fix is confirmed by the latest scan
  EXPECT_EQ(rows[0].status, FindingStatus::Fixed);
  EXPECT_EQ(rows[0].severity, Severity::High);
}

TEST(Case, LimitsAndBadInput) {
  Case c = newCase();
  EXPECT_FALSE(c.addReport("{}", ""));
  EXPECT_FALSE(c.addReport("{\"schema\":\"faina.report\",\"schema_version\":2}", ""));
  EXPECT_FALSE(c.addNote("   ", ""));
  std::string r = exportJson(makeReport({}));
  for (std::size_t i = 0; i < kMaxCaseReports; ++i) ASSERT_TRUE(c.addReport(r, ""));
  EXPECT_FALSE(c.addReport(r, ""));
  EXPECT_EQ(c.reports.back().id, "r" + std::to_string(kMaxCaseReports));
  EXPECT_LE(cleanUserText(std::string(5000, 'x'), kMaxCaseNoteBytes).size(), kMaxCaseNoteBytes + 3);
}

TEST(Case, StrictParsing) {
  EXPECT_EQ(caseFromJson("[").error.id, "error.case_json");
  EXPECT_EQ(caseFromJson("{\"schema\":\"other\"}").error.id, "error.case_invalid");
  EXPECT_EQ(paramValue(caseFromJson("{\"schema\":\"faina.case\",\"schema_version\":1,\"id\":\"xyz\"}").error.params, "field"), "id");
  std::string good = caseToJson(newCase());
  auto j = nlohmann::json::parse(good);
  j["findings"] = {{{"id", "telnet_open"}, {"target", "x"}, {"status", "maybe"}}};
  EXPECT_EQ(paramValue(caseFromJson(j.dump()).error.params, "field"), "findings.status");
  j = nlohmann::json::parse(good);
  j["reports"] = {{{"id", "r1"}, {"report", {{"schema", "faina.report"}, {"schema_version", 2}}}}};
  EXPECT_EQ(paramValue(caseFromJson(j.dump()).error.params, "field"), "reports.report");
  EXPECT_EQ(caseFromJson(std::string(kMaxCaseBytes + 1, ' ')).error.id, "error.case_too_large");
}

TEST(Case, NewerFormatFailsClearlyAndLeavesTheFileAlone) {
  TempDir d;
  CaseStore store(d.path);
  Case c = newCase();
  ASSERT_TRUE(store.save(c));
  // A later Faina wrote version 2; an older backup is next to it.
  auto j = nlohmann::json::parse(caseToJson(c));
  j["schema_version"] = 2;
  j["something_new"] = true;
  std::string newer = j.dump();
  std::ofstream(store.pathOf(c.id), std::ios::binary) << newer;
  std::ofstream(store.pathOf(c.id) + ".bak", std::ios::binary) << caseToJson(c);
  CaseLoad l = store.load(c.id);
  EXPECT_FALSE(l.value);  // no silent fall back to the older backup
  EXPECT_EQ(l.error.id, "error.case_newer");
  EXPECT_EQ(paramValue(l.error.params, "version"), "2");
  EXPECT_EQ(slurp(store.pathOf(c.id)), newer);
  auto list = store.list();
  ASSERT_EQ(list.size(), 1u);
  EXPECT_FALSE(list[0].readable);
  EXPECT_EQ(slurp(store.pathOf(c.id)), newer);
}

TEST(Case, BareReportFromVersion01IsMigratedAndTheOriginalKept) {
  TempDir d;
  CaseStore store(d.path);
  std::string report = exportJson(makeReport({{"192.0.2.1", {}, {{23, ""}}, ""}}));
  // A 0.1 report saved under reports/ is listed for import...
  fs::create_directories(d.path + "/reports");
  std::ofstream(d.path + "/reports/scan-20260101-000000.json") << report;
  ASSERT_EQ(store.legacyReports().size(), 1u);
  CaseLoad l = caseFromJson(report);
  ASSERT_TRUE(l.value);
  EXPECT_TRUE(l.migrated);
  EXPECT_EQ(l.fromVersion, 0);
  ASSERT_EQ(l.value->reports.size(), 1u);
  EXPECT_EQ(l.value->reports[0].startedAt(), "2026-01-01T00:00:00Z");
  // ...and a case file in the old shape keeps a copy when it is saved in the new one.
  Case c = *l.value;
  c.id = "00000000000000aa";
  fs::create_directories(store.dir());
  std::ofstream(store.pathOf(c.id)) << report;
  ASSERT_TRUE(store.save(c, 0));
  EXPECT_EQ(slurp(store.pathOf(c.id) + ".v0.orig"), report);
  CaseLoad again = store.load(c.id);
  ASSERT_TRUE(again.value);
  EXPECT_FALSE(again.migrated);
  EXPECT_EQ(slurp(d.path + "/reports/scan-20260101-000000.json"), report);  // never touched
}

TEST(Case, PowerLossRecoveryUsesTheBackup) {
  TempDir d;
  CaseStore store(d.path);
  Case c = newCase();
  c.title = "Before";
  ASSERT_TRUE(store.save(c));
  // Interrupted between steps 2 and 3 of writeFileAtomic: only .bak and a torn .tmp.
  fs::rename(store.pathOf(c.id), store.pathOf(c.id) + ".bak");
  std::ofstream(store.pathOf(c.id) + ".tmp") << "{\"schema\":\"faina.case\",\"sch";
  Recovered from = Recovered::None;
  CaseLoad l = store.load(c.id, &from);
  ASSERT_TRUE(l.value) << l.error.id;
  EXPECT_EQ(from, Recovered::Backup);
  EXPECT_EQ(l.value->title, "Before");
  ASSERT_EQ(store.list().size(), 1u);
}

TEST(Case, StoreListDeleteOneAndAll) {
  TempDir d;
  CaseStore store(d.path);
  Case a = newCase("00000000000000a1"), b = newCase("00000000000000b2");
  a.updatedAt = "2026-01-01T00:00:00Z";
  b.updatedAt = "2026-02-01T00:00:00Z";
  ASSERT_TRUE(store.save(a));
  ASSERT_TRUE(store.save(b));
  std::ofstream(store.dir() + "/notes.txt") << "not a case";
  auto list = store.list();
  ASSERT_EQ(list.size(), 2u);
  EXPECT_EQ(list[0].id, b.id);  // most recent first
  ASSERT_EQ(store.exportCase(a, echoTr).size(), 2u);
  EXPECT_TRUE(store.remove(a.id));
  EXPECT_FALSE(fs::exists(d.path + "/exports/case-" + a.id + ".html"));
  ASSERT_EQ(store.list().size(), 1u);
  std::ofstream(store.dir() + "/trust-ledger.json") << "{}";  // #30 keeps its file here
  ASSERT_TRUE(store.save(a));
  std::ofstream(store.pathOf(a.id) + ".bak") << "x";
  EXPECT_TRUE(store.removeAll());
  EXPECT_TRUE(store.list().empty());
  EXPECT_TRUE(fs::exists(store.dir() + "/trust-ledger.json"));
  EXPECT_FALSE(fs::exists(store.pathOf(a.id) + ".bak"));
  EXPECT_FALSE(fs::exists(d.path + "/exports"));
}

TEST(Case, HtmlEscapesEveryValueFromTheNetworkAndTheUser) {
  Case c = newCase();
  c.title = "<script>alert(1)</script>";
  Report r = makeReport({{"192.0.2.1", {"<img src=x onerror=alert(2)>.local"}, {{80, "\"><svg onload=alert(3)>"}}, ""}});
  c.addReport(exportJson(r), "");
  r.services[0].product = "<b>new</b>";
  c.addReport(exportJson(r), "");
  c.addNote("</p><iframe src=//x>", "");
  c.setStatus("telnet_open", "<x>", FindingStatus::Open, "");
  c.findings[0].note = "' onmouseover='alert(4)";
  c.addInspection("upnp", ojson{{"description", "<a href=javascript:alert(5)>"}}, "");
  std::string html = caseToHtml(c, echoTr);
  for (const char* bad : {"<script", "<img", "<svg", "<iframe", "<a href", "<b>", "<x>", "' onmouseover"})
    EXPECT_EQ(html.find(bad), std::string::npos) << bad;
  EXPECT_NE(html.find("&lt;script&gt;"), std::string::npos);
  EXPECT_NE(html.find("Content-Security-Policy"), std::string::npos);
  EXPECT_EQ(htmlEscape("<&>\"'"), "&lt;&amp;&gt;&quot;&#39;");
}

TEST(Case, IdsAndTimes) {
  std::string id = newCaseId([](std::uint8_t* b, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) b[i] = static_cast<std::uint8_t>(i * 17);
    return true;
  });
  EXPECT_EQ(id, "0011223344556677");
  EXPECT_TRUE(validCaseId(id));
  EXPECT_FALSE(validCaseId("../../etc/passwd"));
  EXPECT_FALSE(validCaseId("0011223344556677/"));
  EXPECT_EQ(caseTime(1767225600, true), "2026-01-01T00:00:00Z");
  EXPECT_EQ(caseTime(1767225600, false), "");
  for (FindingStatus s : allFindingStatuses()) EXPECT_EQ(findingStatusFromId(findingStatusId(s)), s);
}
