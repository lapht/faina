// SPDX-License-Identifier: GPL-3.0-or-later
// faina-cli: drives the Faina engine from a terminal. Every user-facing
// string comes from resources/i18n/<locale>/cli.json and friends.
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "faina/compare.hpp"
#include "faina/discovery.hpp"
#include "faina/findings.hpp"
#include "faina/http.hpp"
#include "faina/i18n.hpp"
#include "faina/report.hpp"
#include "faina/scan.hpp"
#include "faina/script.hpp"
#include "faina/script_engine.hpp"
#include "faina/signatures.hpp"
#include "faina/text.hpp"
#include "faina/tls.hpp"
#include "faina/toolbox.hpp"
#include "faina/version.hpp"

namespace fs = std::filesystem;
using faina::i18n::Catalog;

namespace {

faina::CancelToken g_cancel;
extern "C" void onSigint(int) { g_cancel.cancel(); }

struct Args {
  std::vector<std::string> positional;
  std::map<std::string, std::string> options;  // --key value / --key=value
  std::vector<std::string> flags;              // --flag
  bool has(const std::string& f) const { return std::find(flags.begin(), flags.end(), f) != flags.end(); }
  std::string opt(const std::string& k, const std::string& def = "") const {
    auto it = options.find(k);
    return it == options.end() ? def : it->second;
  }
};

// Options that take a value; everything else starting with "--" is a flag.
const std::vector<std::string> kValueOptions = {
    "lang", "resources", "data", "lessons", "json", "max-hosts", "concurrency", "interval", "timeout", "ports",
    "port", "host", "sni", "ca-file", "mdns-addr", "ssdp-addr", "listen", "file", "layout", "layouts"};

Args parseArgs(int argc, char** argv) {
  Args a;
  for (int i = 1; i < argc; ++i) {
    std::string s = argv[i];
    if (s.rfind("--", 0) == 0 && s.size() > 2) {
      std::string key = s.substr(2), val;
      auto eq = key.find('=');
      if (eq != std::string::npos) {
        val = key.substr(eq + 1);
        key = key.substr(0, eq);
        a.options[key] = val;
      } else if (std::find(kValueOptions.begin(), kValueOptions.end(), key) != kValueOptions.end() && i + 1 < argc) {
        a.options[key] = argv[++i];
      } else {
        a.flags.push_back(key);
      }
    } else {
      a.positional.push_back(s);
    }
  }
  return a;
}

std::string exeDir(const char* argv0) {
  std::error_code ec;
  fs::path p = fs::canonical("/proc/self/exe", ec);
  if (ec) p = fs::absolute(argv0, ec);
  return p.parent_path().string();
}

// Finds a resource directory: explicit option, $FAINA_HOME/<sub>,
// <exe>/../share/faina/<sub>, then the source tree this binary was built from.
std::string findDir(const Args& a, const std::string& option, const std::string& sub, const std::string& exe) {
  if (!a.opt(option).empty()) return a.opt(option);
  std::vector<std::string> candidates;
  if (const char* home = std::getenv("FAINA_HOME")) candidates.push_back(std::string(home) + "/" + sub);
  candidates.push_back(exe + "/../share/faina/" + sub);
#ifdef FAINA_SOURCE_DIR
  candidates.push_back(std::string(FAINA_SOURCE_DIR) + "/" + sub);
#endif
  std::error_code ec;
  for (const auto& c : candidates)
    if (fs::is_directory(c, ec)) return c;
  return candidates.back();
}

std::vector<std::string> availableLocales(const std::string& i18nDir) {
  std::vector<std::string> out;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(i18nDir, ec))
    if (e.is_directory()) out.push_back(e.path().filename().string());
  return out;
}

class Cli {
 public:
  Cli(Args args, std::string exe) : a_(std::move(args)), exe_(std::move(exe)) {}

  int run() {
    i18nDir_ = findDir(a_, "resources", "resources/i18n", exe_);
    std::string requested = a_.opt("lang");
    if (requested.empty())
      for (const char* env : {"FAINA_LANG", "LC_ALL", "LC_MESSAGES", "LANG"})
        if (const char* v = std::getenv(env); v && *v && std::string(v) != "C" && std::string(v) != "POSIX") {
          requested = v;
          break;
        }
    std::string locale = faina::i18n::resolveLocale(requested, availableLocales(i18nDir_));
    if (!cat_.load(i18nDir_, locale)) {
      // Without strings there is nothing sensible to print but the path.
      std::fprintf(stderr, "faina-cli: i18n directory not found: %s\n", i18nDir_.c_str());
      return 2;
    }
    quiet_ = a_.has("quiet") || !isatty(STDERR_FILENO);
    jsonToStdout_ = a_.opt("json") == "-";
    policy_.allowPublic = a_.has("i-am-authorized");
    unsigned long maxHosts = 1024;
    if (!a_.opt("max-hosts").empty() && !faina::parseUint(a_.opt("max-hosts"), 65536, maxHosts))
      return fail({"error.invalid_number", {{"option", "--max-hosts"}}});
    policy_.maxAddresses = maxHosts;

    if (a_.positional.empty() || a_.has("help") || a_.positional[0] == "help") return help();
    const std::string cmd = a_.positional[0];
    if (cmd == "version") {
      say(cat_.tr("cli.version", {{"version", faina::version()}}));
      return 0;
    }
    if (cmd == "discover") return discover();
    if (cmd == "scan") return scan();
    if (cmd == "http") return http();
    if (cmd == "tls") return tls();
    if (cmd == "tool") return tool();
    if (cmd == "lesson") return lesson();
    if (cmd == "signatures") return signatures();
    if (cmd == "compare") return compare();
    if (cmd == "script") return script();
    return fail({"error.unknown_command", {{"command", faina::sanitizeForDisplay(cmd, 64)}}});
  }

 private:
  Args a_;
  std::string exe_, i18nDir_;
  Catalog cat_;
  bool quiet_ = false;
  bool jsonToStdout_ = false;
  faina::TargetPolicy policy_;
  faina::Platform& platform_ = faina::posixPlatform();

  // With --json -, stdout carries only the report; human output goes to stderr.
  void say(const std::string& s) { (jsonToStdout_ ? std::cerr : std::cout) << s << "\n"; }

  int fail(const faina::Message& m, int code = 1) {
    std::cerr << cat_.tr("cli.error_prefix") << " " << cat_.tr(m) << "\n";
    return code;
  }

  int help() {
    say(cat_.tr("cli.help", {{"version", faina::version()}}));
    return a_.positional.empty() && !a_.has("help") ? 1 : 0;
  }

  faina::ProgressFn progress() {
    if (quiet_) return {};
    return [this](const char* phase, std::size_t done, std::size_t total) {
      std::fprintf(stderr, "\r\x1b[K%s %zu/%zu", cat_.tr(std::string("cli.") + phase).c_str(), done, total);
      if (done == total) std::fprintf(stderr, "\n");
      std::fflush(stderr);
    };
  }

  bool intOpt(const std::string& name, unsigned long max, int& out) {
    if (a_.opt(name).empty()) return true;
    unsigned long v = 0;
    if (!faina::parseUint(a_.opt(name), max, v)) return false;
    out = static_cast<int>(v);
    return true;
  }

  bool engineOptions(faina::EngineOptions& e, int& timeoutMs) {
    return intOpt("concurrency", 64, e.maxInFlight) && intOpt("interval", 10000, e.startIntervalMs) &&
           intOpt("timeout", 60000, timeoutMs) && e.maxInFlight >= 1;
  }

  // Resolves "host", "a.b.c.d" or "a.b.c.d/n". Checks the policy.
  faina::Result<faina::Cidr> resolveTarget(const std::string& spec, bool allowCidr) {
    using R = faina::Result<faina::Cidr>;
    std::optional<faina::Cidr> c;
    if (spec.find('/') != std::string::npos) {
      if (!allowCidr) return R::fail("error.cidr_not_allowed", {{"target", faina::sanitizeForDisplay(spec, 64)}});
      c = faina::Cidr::parse(spec);
      if (!c) return R::fail("error.invalid_cidr", {{"input", faina::sanitizeForDisplay(spec, 64)}});
    } else if (auto ip = faina::Ipv4::parse(spec)) {
      c = faina::Cidr{*ip, 32};
    } else {
      addrinfo hints{};
      hints.ai_family = AF_INET;
      hints.ai_socktype = SOCK_STREAM;
      addrinfo* res = nullptr;
      if (spec.size() > 253 || ::getaddrinfo(spec.c_str(), nullptr, &hints, &res) != 0 || res == nullptr)
        return R::fail("error.resolve_failed", {{"host", faina::sanitizeForDisplay(spec, 64)}});
      auto* sa = reinterpret_cast<sockaddr_in*>(res->ai_addr);
      c = faina::Cidr{faina::Ipv4{ntohl(sa->sin_addr.s_addr)}, 32};
      ::freeaddrinfo(res);
    }
    auto ok = faina::checkTarget(*c, policy_);
    if (!ok) return ok.error();
    if (!faina::isLocalScope(faina::classify(c->network))) note({"note.public_target_authorized", {{"target", c->str()}}});
    return *c;
  }

  void note(const faina::Message& m) { std::cerr << cat_.tr("cli.note_prefix") << " " << cat_.tr(m) << "\n"; }

  void printFindings(const std::vector<faina::Finding>& findings) {
    if (findings.empty()) {
      say(cat_.tr("cli.no_findings"));
      return;
    }
    say("\n" + cat_.tr("cli.findings_header", {{"count", std::to_string(findings.size())}}));
    std::vector<faina::Finding> sorted = findings;
    std::stable_sort(sorted.begin(), sorted.end(), [](const faina::Finding& x, const faina::Finding& y) { return x.severity > y.severity; });
    for (const auto& f : sorted) {
      std::string key = "finding." + f.id;
      say("\n[" + cat_.tr(std::string("common.severity.") + faina::severityId(f.severity)) + "] " + cat_.tr(key + ".title", f.params) +
          "  (" + f.target + ")");
      say("  " + cat_.tr("cli.label.why") + " " + cat_.tr(key + ".explain", f.params));
      say("  " + cat_.tr("cli.label.fix") + " " + cat_.tr(key + ".fix", f.params));
      if (cat_.has(key + ".quip")) say("  " + cat_.tr("cli.label.mascot") + " " + cat_.tr(key + ".quip", f.params));
      if (!f.evidence.empty()) say("  " + cat_.tr("cli.label.evidence") + " " + f.evidence);
      say("  " + cat_.tr("cli.label.lesson") + " faina-cli lesson " + f.lesson);
    }
  }

  faina::Report baseReport(const std::string& command, const std::string& target) {
    faina::Report r;
    r.meta.command = command;
    r.meta.target = target;
    r.meta.platform = platform_.name();
    r.meta.startedAt = platform_.wallClockUnix();
    r.meta.clockPlausible = faina::isClockPlausible(r.meta.startedAt);
    return r;
  }

  int finish(faina::Report& r) {
    r.cancelled = r.cancelled || g_cancel.cancelled();
    if (r.cancelled) note({"note.cancelled", {}});
    std::string out = a_.opt("json");
    if (!out.empty()) {
      std::string json = faina::exportJson(r);
      if (out == "-") {
        std::cout << json;
      } else {
        std::ofstream f(out, std::ios::binary | std::ios::trunc);
        if (!f || !(f << json)) return fail({"error.write_failed", {{"path", out}}});
        note({"note.report_written", {{"path", out}}});
      }
    }
    return r.cancelled ? 130 : 0;
  }

  bool endpointOpt(const std::string& name, faina::Endpoint& e) {
    std::string v = a_.opt(name);
    if (v.empty()) return true;
    auto colon = v.rfind(':');
    unsigned long port = 0;
    auto ip = faina::Ipv4::parse(v.substr(0, colon));
    if (colon == std::string::npos || !ip || !faina::parseUint(v.substr(colon + 1), 65535, port)) return false;
    e = {*ip, static_cast<std::uint16_t>(port)};
    return true;
  }

  // ---- discover ----
  int discover() {
    faina::DiscoveryOptions o;
    std::vector<faina::Message> notes;
    if (a_.positional.size() > 1) {
      auto c = resolveTarget(a_.positional[1], true);
      if (!c) return fail(c.error());
      o.network = *c;
    } else {
      auto c = faina::defaultLocalNetwork(platform_, policy_.maxAddresses, &notes);
      if (!c) return fail({"error.no_local_network", {}});
      auto ok = faina::checkTarget(*c, policy_);
      if (!ok) return fail(ok.error());
      o.network = *c;
    }
    for (const auto& n : notes) note(n);
    o.useIcmp = !a_.has("no-icmp");
    o.useTcp = !a_.has("no-tcp");
    o.useMdns = !a_.has("no-mdns");
    o.useSsdp = !a_.has("no-ssdp");
    int timeout = o.tcpTimeoutMs, listen = o.mdns.listenMs;
    if (!engineOptions(o.engine, timeout) || !intOpt("listen", 30000, listen)) return fail({"error.invalid_options", {}});
    o.tcpTimeoutMs = timeout;
    o.ping.timeoutMs = std::max(timeout, 300);
    o.mdns.listenMs = o.ssdp.listenMs = listen;
    if (!endpointOpt("mdns-addr", o.mdns.destination) || !endpointOpt("ssdp-addr", o.ssdp.destination))
      return fail({"error.invalid_options", {}});

    say(cat_.tr("cli.discover.start", {{"network", o.network.str()}, {"count", std::to_string(o.network.hosts().size())}}));
    faina::Report r = baseReport("discover", o.network.str());
    auto rep = faina::discoverHosts(platform_, o, &g_cancel, progress());
    for (const auto& n : rep.notes) note(n);
    say(cat_.tr("cli.discover.found", {{"count", std::to_string(rep.hosts.size())}}));
    for (const auto& h : rep.hosts) {
      std::string methods;
      for (const auto& m : h.methods) methods += (methods.empty() ? "" : ", ") + cat_.tr("common.method." + m);
      std::string line = "  " + h.address.str() + "  [" + methods + "]";
      if (h.rttMs >= 0) line += "  " + cat_.tr("cli.discover.rtt", {{"ms", std::to_string(h.rttMs)}});
      say(line);
      for (const auto& n : h.names) say("    " + cat_.tr("cli.discover.name") + " " + n);
      for (const auto& s : h.services) say("    " + cat_.tr("cli.discover.service") + " " + s);
      if (!h.ssdpServer.empty()) say("    " + cat_.tr("cli.discover.ssdp") + " " + h.ssdpServer);
    }
    printFindings(rep.findings);
    r.findings = rep.findings;
    r.cancelled = rep.cancelled;
    r.discovery = std::move(rep);
    return finish(r);
  }

  // ---- scan ----
  int scan() {
    if (a_.positional.size() < 2) return fail({"error.missing_target", {}});
    auto c = resolveTarget(a_.positional[1], true);
    if (!c) return fail(c.error());
    std::string spec = a_.opt("ports", "quick");
    std::vector<std::uint16_t> ports;
    if (spec == "quick") {
      ports = faina::quickPorts();
    } else {
      auto p = faina::parsePortList(spec);
      if (!p) return fail(p.error());
      ports = *p;
    }
    faina::ScanOptions so;
    if (!engineOptions(so.engine, so.connectTimeoutMs)) return fail({"error.invalid_options", {}});
    std::vector<faina::Ipv4> hosts = c->prefix == 32 ? std::vector<faina::Ipv4>{c->network} : c->hosts();

    say(cat_.tr("cli.scan.start", {{"target", c->str()}, {"ports", std::to_string(ports.size())},
                                   {"concurrency", std::to_string(so.engine.maxInFlight)}}));
    faina::Report r = baseReport("scan", c->str());
    auto results = faina::scanPorts(platform_, hosts, ports, so, &g_cancel, progress());
    r.portsProbed = results.size();
    std::vector<faina::PortResult> open;
    std::size_t closed = 0, filtered = 0;
    for (const auto& p : results) {
      if (p.state == faina::TcpState::Open) open.push_back(p);
      else if (p.state == faina::TcpState::Refused) ++closed;
      else ++filtered;
    }
    say(cat_.tr("cli.scan.summary", {{"open", std::to_string(open.size())}, {"closed", std::to_string(closed)},
                                     {"filtered", std::to_string(filtered)}}));
    r.ports = open;

    if (!a_.has("no-identify") && !open.empty() && !g_cancel.cancelled()) {
      std::string dataDir = findDir(a_, "data", "data/signatures", exe_);
      auto db = faina::SignatureDb::loadDirectory(dataDir);
      if (!db) return fail(db.error());
      faina::IdentifyOptions io;
      io.httpHost = a_.opt("host");
      r.services = faina::identifyServices(platform_, open, *db, io, &g_cancel, progress());
      for (const auto& s : r.services) {
        std::string line = "  " + s.address.str() + ":" + std::to_string(s.port) + "  " + s.service;
        if (!s.product.empty()) line += "  " + s.product;
        if (!s.version.empty()) line += " " + s.version;
        if (s.tls) line += "  [" + cat_.tr("cli.scan.tls") + "]";
        line += "  (" + cat_.tr("cli.scan.confidence") + " " + cat_.tr(std::string("common.confidence.") + faina::confidenceId(s.confidence)) + ")";
        say(line);
        for (const auto& e : s.evidence)
          say("      " + cat_.tr("cli.scan.evidence", {{"probe", cat_.tr("common.probe." + e.probe)}}) + " " + e.excerpt);
      }
      r.findings = faina::serviceFindings(r.services);
    } else {
      for (const auto& p : open) say("  " + p.address.str() + ":" + std::to_string(p.port) + "  " + cat_.tr("common.state.open"));
    }
    printFindings(r.findings);
    return finish(r);
  }

  // "http://host:port/path", "host:port", "host"
  struct UrlParts {
    std::string host;
    std::uint16_t port = 0;
    bool tls = false;
    bool tlsGiven = false;
    std::string path = "/";
  };

  bool parseUrl(const std::string& in, UrlParts& u) {
    std::string s = in;
    if (faina::startsWithIcase(s, "https://")) {
      u.tls = u.tlsGiven = true;
      s = s.substr(8);
    } else if (faina::startsWithIcase(s, "http://")) {
      u.tlsGiven = true;
      s = s.substr(7);
    }
    auto slash = s.find('/');
    if (slash != std::string::npos) {
      u.path = s.substr(slash);
      s = s.substr(0, slash);
    }
    auto colon = s.rfind(':');
    if (colon != std::string::npos) {
      unsigned long p = 0;
      if (!faina::parseUint(s.substr(colon + 1), 65535, p) || p == 0) return false;
      u.port = static_cast<std::uint16_t>(p);
      s = s.substr(0, colon);
    }
    u.host = s;
    return !u.host.empty();
  }

  int http() {
    if (a_.positional.size() < 2) return fail({"error.missing_target", {}});
    UrlParts u;
    if (!parseUrl(a_.positional[1], u)) return fail({"error.invalid_url", {{"input", faina::sanitizeForDisplay(a_.positional[1], 80)}}});
    if (a_.has("tls")) u.tls = true;
    if (!a_.opt("port").empty()) {
      int p = 0;
      if (!intOpt("port", 65535, p) || p == 0) return fail({"error.invalid_options", {}});
      u.port = static_cast<std::uint16_t>(p);
    }
    if (u.port == 0) u.port = u.tls ? 443 : 80;
    auto c = resolveTarget(u.host, false);
    if (!c) return fail(c.error());
    faina::HttpTarget t;
    t.address = c->network;
    t.port = u.port;
    t.tls = u.tls;
    t.host = a_.opt("host", faina::Ipv4::parse(u.host) ? std::string() : u.host);
    t.path = u.path;
    faina::HttpCheckOptions ho;
    if (!intOpt("timeout", 60000, ho.readTimeoutMs)) return fail({"error.invalid_options", {}});
    std::string label = (u.tls ? "https://" : "http://") + u.host + ":" + std::to_string(u.port) + t.path;
    say(cat_.tr("cli.http.start", {{"url", faina::sanitizeForDisplay(label, 200)}}));
    faina::Report r = baseReport("http", label);
    auto rep = faina::checkHttp(platform_, t, ho);
    if (!rep.ok) {
      r.http.push_back({label, rep});
      int rc = fail({rep.error, {{"target", label}}});
      finish(r);
      return rc;
    }
    say(cat_.tr("cli.http.status", {{"status", std::to_string(rep.status)}}));
    if (!rep.location.empty()) say(cat_.tr("cli.http.location", {{"location", rep.location}}));
    say(cat_.tr("cli.http.headers"));
    for (const auto& h : rep.headers) say("  " + h.name + ": " + h.value);
    r.findings = rep.findings;
    r.http.push_back({label, rep});
    printFindings(r.findings);
    return finish(r);
  }

  int tls() {
    if (a_.positional.size() < 2) return fail({"error.missing_target", {}});
    UrlParts u;
    if (!parseUrl(a_.positional[1], u)) return fail({"error.invalid_url", {{"input", faina::sanitizeForDisplay(a_.positional[1], 80)}}});
    if (!a_.opt("port").empty()) {
      int p = 0;
      if (!intOpt("port", 65535, p) || p == 0) return fail({"error.invalid_options", {}});
      u.port = static_cast<std::uint16_t>(p);
    }
    if (u.port == 0) u.port = 443;
    auto c = resolveTarget(u.host, false);
    if (!c) return fail(c.error());
    std::string sni = a_.opt("sni", faina::Ipv4::parse(u.host) ? std::string() : u.host);
    std::string nameToCheck = sni.empty() ? u.host : sni;
    std::string label = u.host + ":" + std::to_string(u.port);
    say(cat_.tr("cli.tls.start", {{"target", faina::sanitizeForDisplay(label, 120)}}));
    faina::Report r = baseReport("tls", label);
    faina::TlsTargetReport tr;
    tr.target = label;

    if (!a_.has("no-versions")) {
      faina::TlsProbeOptions po;
      if (!intOpt("timeout", 60000, po.readTimeoutMs)) return fail({"error.invalid_options", {}});
      tr.versions = faina::probeTlsVersions(platform_, c->network, u.port, sni, po, &g_cancel);
      say(cat_.tr("cli.tls.versions"));
      for (const auto& v : tr.versions)
        say("  " + std::string(faina::tlsVersionId(v.version)) + ": " + cat_.tr(std::string("common.support.") + faina::versionSupportId(v.support)));
      auto vf = faina::versionFindings(tr.versions, label);
      r.findings.insert(r.findings.end(), vf.begin(), vf.end());
    }
    faina::TlsCertOptions co;
    co.caBundlePath = a_.opt("ca-file");
    if (co.caBundlePath.empty() && !a_.has("no-ca")) {
      std::error_code ec;
      for (const char* p : {"/etc/ssl/certs/ca-certificates.crt", "/etc/ssl/cert.pem", "/etc/pki/tls/certs/ca-bundle.crt"})
        if (fs::exists(p, ec)) {
          co.caBundlePath = p;
          break;
        }
    }
    auto cr = faina::inspectCertificate(platform_, c->network, u.port, nameToCheck, sni, co);
    if (!cr.handshakeOk) {
      note({cr.error, {{"target", label}}});
    } else {
      say(cat_.tr("cli.tls.negotiated", {{"version", cr.negotiatedVersion}, {"cipher", cr.cipherSuite}}));
      for (std::size_t i = 0; i < cr.chain.size(); ++i) {
        const auto& ci = cr.chain[i];
        say(cat_.tr("cli.tls.cert", {{"index", std::to_string(i)}, {"subject", ci.subject}}));
        say("    " + cat_.tr("cli.tls.issuer") + " " + ci.issuer);
        say("    " + cat_.tr("cli.tls.validity", {{"from", ci.notBefore}, {"to", ci.notAfter}}));
        std::string names;
        for (const auto& n : ci.dnsNames) names += (names.empty() ? "" : ", ") + n;
        for (const auto& n : ci.ipAddresses) names += (names.empty() ? "" : ", ") + n;
        if (!names.empty()) say("    " + cat_.tr("cli.tls.names") + " " + names);
        say("    " + cat_.tr("cli.tls.key", {{"type", ci.keyType}, {"bits", std::to_string(ci.keyBits)}, {"sig", ci.signatureAlgorithm}}));
      }
      say(cat_.tr("cli.tls.trust", {{"trust", cat_.tr(std::string("common.trust.") + faina::chainTrustId(cr.trust))}}));
      if (cr.daysLeft) say(cat_.tr("cli.tls.days_left", {{"days", std::to_string(*cr.daysLeft)}}));
      auto cf = faina::certificateFindings(cr, label);
      r.findings.insert(r.findings.end(), cf.begin(), cf.end());
    }
    tr.certificate = cr;
    r.tls.push_back(std::move(tr));
    printFindings(r.findings);
    return finish(r);
  }

  // ---- tool ----
  std::string input(std::size_t index) {
    if (!a_.opt("file").empty()) {
      std::ifstream f(a_.opt("file"), std::ios::binary);
      std::stringstream ss;
      ss << f.rdbuf();
      return ss.str();
    }
    if (a_.positional.size() > index) return a_.positional[index];
    std::stringstream ss;
    ss << std::cin.rdbuf();
    std::string s = ss.str();
    if (!s.empty() && s.back() == '\n') s.pop_back();
    return s;
  }

  int printResult(const faina::Result<std::string>& r, bool binarySafe) {
    if (!r) return fail(r.error());
    say(binarySafe ? faina::sanitizeForDisplay(*r, faina::toolbox::kMaxInput) : *r);
    return 0;
  }

  int tool() {
    namespace tb = faina::toolbox;
    if (a_.positional.size() < 2) return help();
    const std::string t = a_.positional[1];
    const std::string sub = a_.positional.size() > 2 ? a_.positional[2] : "";
    if (t == "hash") {
      if (sub.empty()) return fail({"error.missing_argument", {{"name", "algorithm"}}});
      return printResult(tb::hash(sub, input(3)), false);
    }
    if (t == "base64" || t == "hex" || t == "url") {
      if (sub != "encode" && sub != "decode") return fail({"error.missing_argument", {{"name", "encode|decode"}}});
      std::string in = input(3);
      if (t == "base64") return sub == "encode" ? printResult(tb::base64Encode(in, a_.has("url-safe")), false) : printResult(tb::base64Decode(in), true);
      if (t == "hex") return sub == "encode" ? printResult(tb::hexEncode(in), false) : printResult(tb::hexDecode(in), true);
      return sub == "encode" ? printResult(tb::urlEncode(in), false) : printResult(tb::urlDecode(in), true);
    }
    if (t == "jwt") {
      auto r = tb::decodeJwt(input(2));
      if (!r) return fail(r.error());
      say(cat_.tr("cli.jwt.header"));
      say(r->headerJson);
      say(cat_.tr("cli.jwt.payload"));
      say(r->payloadJson);
      for (const auto& n : r->notes) say("! " + cat_.tr(n));
      return 0;
    }
    if (t == "subnet") {
      std::string in = a_.positional.size() > 3 ? a_.positional[2] + " " + a_.positional[3] : input(2);
      auto r = faina::subnetInfo(in);
      if (!r) return fail(r.error());
      const auto& s = *r;
      say(cat_.tr("cli.subnet.network") + " " + s.cidr.str());
      say(cat_.tr("cli.subnet.mask") + " " + s.mask.str());
      say(cat_.tr("cli.subnet.wildcard") + " " + s.wildcard.str());
      say(cat_.tr("cli.subnet.broadcast") + " " + s.broadcast.str());
      if (s.firstHost) say(cat_.tr("cli.subnet.range") + " " + s.firstHost->str() + " - " + s.lastHost->str());
      say(cat_.tr("cli.subnet.addresses") + " " + std::to_string(s.addresses));
      say(cat_.tr("cli.subnet.hosts") + " " + std::to_string(s.usableHosts));
      say(cat_.tr("cli.subnet.scope") + " " + cat_.tr(std::string("common.scope.") + faina::scopeId(s.scope)));
      return 0;
    }
    return fail({"error.unknown_command", {{"command", faina::sanitizeForDisplay(t, 64)}}});
  }

  // ---- lessons ----
  int lesson() {
    std::string dir = findDir(a_, "lessons", "content/lessons", exe_);
    if (a_.positional.size() < 2 || a_.has("list")) {
      std::error_code ec;
      std::vector<std::string> ids;
      for (const auto& e : fs::directory_iterator(dir + "/" + faina::i18n::kReferenceLocale, ec))
        if (e.path().extension() == ".md") ids.push_back(e.path().stem().string());
      std::sort(ids.begin(), ids.end());
      say(cat_.tr("cli.lesson.list"));
      for (const auto& id : ids) say("  " + id);
      return 0;
    }
    std::string id = a_.positional[1];
    if (id.find('/') != std::string::npos || id.find('.') != std::string::npos)
      return fail({"error.lesson_not_found", {{"id", faina::sanitizeForDisplay(id, 64)}}});
    for (const std::string& loc : {cat_.locale(), std::string(faina::i18n::kReferenceLocale)}) {
      std::ifstream f(dir + "/" + loc + "/" + id + ".md", std::ios::binary);
      if (!f) continue;
      std::stringstream ss;
      ss << f.rdbuf();
      std::cout << ss.str();
      return 0;
    }
    return fail({"error.lesson_not_found", {{"id", id}}});
  }

  // ---- script (USB Script Studio, #17 #18 #19) ----
  // script check FILE | script simulate FILE [--layout ID] | script layouts
  // Nothing here sends keys anywhere: the CLI only checks and simulates.
  int script() {
    namespace sc = faina::script;
    const std::string sub = a_.positional.size() > 1 ? a_.positional[1] : "";
    std::string layoutsDir = findDir(a_, "layouts", "data/layouts", exe_);
    std::vector<faina::Message> layoutErrors;
    auto layouts = sc::loadLayouts(layoutsDir, &layoutErrors);
    for (const auto& e : layoutErrors) std::cerr << cat_.tr("cli.error_prefix") << " " << cat_.tr(e) << "\n";
    const std::string loc = cat_.locale();
    if (sub == "layouts") {
      for (const auto& l : layouts)
        say(cat_.tr("script.cli.layout_line", {{"id", l.id()}, {"name", l.name(loc)}, {"hosts", l.hosts(loc)}}));
      return layoutErrors.empty() ? 0 : 1;
    }
    if ((sub != "check" && sub != "simulate") || a_.positional.size() < 3) {
      std::cerr << cat_.tr("script.cli.usage") << "\n";
      return 2;
    }
    const std::string& path = a_.positional[2];
    std::ifstream in(path, std::ios::binary);
    if (!in) return fail({"script.cli.read_error", {{"file", faina::sanitizeForDisplay(path, 256)}}});
    // Read one byte more than the limit, so an oversized file is reported as such.
    sc::Limits lim;
    std::string src(lim.maxBytes + 1, '\0');
    in.read(&src[0], static_cast<std::streamsize>(src.size()));
    src.resize(static_cast<std::size_t>(in.gcount()));
    auto parsed = sc::parse(src, lim);

    std::vector<sc::Diagnostic> diags = parsed.diagnostics;
    const sc::Layout* layout = nullptr;
    std::string wanted = a_.opt("layout", loc == "it" ? "it-IT" : "en-US");
    for (const auto& l : layouts)
      if (l.id() == wanted) layout = &l;
    if (sub == "simulate" && !layout) {
      std::string list;
      for (const auto& l : layouts) list += (list.empty() ? "" : ", ") + l.id();
      return fail({"script.cli.layout_unknown", {{"layout", faina::sanitizeForDisplay(wanted, 32)}, {"list", list}}});
    }
    sc::Program program;
    if (layout && parsed.ok()) {
      // Script events survive only without errors; layout problems come next.
      program = sc::compile(parsed, *layout);
      for (const auto& d : program.diagnostics) diags.push_back(d);
    }
    say(cat_.tr("script.cli.summary", {{"lines", std::to_string(parsed.stats.lines)},
                                       {"commands", std::to_string(parsed.stats.commands)},
                                       {"chars", std::to_string(parsed.stats.typedChars)},
                                       {"seconds", std::to_string((parsed.stats.estimatedMs + 999) / 1000)}}));
    if (parsed.compat) say(cat_.tr("script.cli.compat"));
    std::size_t errors = 0;
    for (const auto& d : diags) {
      bool err = d.level == sc::Diagnostic::Level::Error;
      errors += err ? 1 : 0;
      say("  " + cat_.tr(err ? "script.level.error" : "script.level.warning") + ": " + cat_.tr(d.message));
    }
    if (diags.empty()) say(cat_.tr("script.cli.ok"));
    else say(cat_.tr("script.cli.counts", {{"errors", std::to_string(errors)}, {"warnings", std::to_string(diags.size() - errors)}}));
    if (sub == "check") return errors ? 1 : 0;

    if (errors) {
      say(cat_.tr("script.cli.not_simulated"));
      return 1;
    }
    say("");
    say(cat_.tr("script.cli.simulate_header", {{"layout", layout->name(loc)}}));
    say(cat_.tr("script.cli.steps_header"));
    sc::SimulatorOutput sim(*layout);
    sc::Player player(program, sim);
    std::uint64_t t = 0;
    player.start(t);
    std::size_t shown = 0;
    while (!player.ended()) {
      std::size_t before = player.position();
      player.tick(t);
      for (std::size_t i = before; i < player.position(); ++i) {
        const auto& st = program.steps[i];
        if (st.kind == sc::Step::Kind::Release) continue;
        if (shown++ < 400) {
          char head[32];
          std::snprintf(head, sizeof(head), "%4d  %6.2f s  ", st.line, static_cast<double>(t) / 1000.0);
          say(head + faina::sanitizeForDisplay(st.label, 80));
        }
      }
      t += 1;
    }
    if (shown > 400) say("  ... (" + std::to_string(shown - 400) + ")");
    say("");
    say(cat_.tr("script.cli.received_header"));
    for (auto l : faina::splitLines(sim.received(), 4096)) say(faina::sanitizeForDisplay(l, 4096));
    return player.state() == sc::PlayerState::Finished ? 0 : 1;
  }

  // ---- signatures (contributor tool) ----
  // compare <before.json> <after.json>: what changed between two saved reports (#29).
  int compare() {
    if (a_.positional.size() < 3) return fail({"error.missing_argument", {{"name", "before.json after.json"}}});
    faina::ScanView views[2];
    for (int i = 0; i < 2; ++i) {
      const std::string& path = a_.positional[static_cast<std::size_t>(i) + 1];
      std::ifstream in(path, std::ios::binary);
      if (!in) return fail({"error.read_failed", {{"path", faina::sanitizeForDisplay(path, 256)}}});
      std::stringstream ss;
      ss << in.rdbuf();
      auto v = faina::scanViewFromJson(ss.str());
      if (!v) return fail(v.error());
      views[i] = v.value();
    }
    faina::ScanDiff d = faina::compareScans(views[0], views[1]);
    std::string out = a_.opt("json");
    if (!out.empty()) {
      std::string json = faina::scanDiffJson(views[0], views[1], d);
      if (out == "-") {
        std::cout << json;
      } else {
        std::ofstream f(out, std::ios::binary);
        if (!f || !(f << json)) return fail({"error.write_failed", {{"path", out}}});
      }
    }
    auto label = [](const faina::ScanViewHost& h) {
      return h.names.empty() ? h.address.str() : *h.names.begin() + " (" + h.address.str() + ")";
    };
    say(cat_.tr("case.compare.summary_sub", {{"added", std::to_string(d.added.size())},
                                             {"missing", std::to_string(d.missing.size())},
                                             {"changed", std::to_string(std::count_if(d.matched.begin(), d.matched.end(),
                                                                                      [](const faina::HostDiff& h) { return !h.unchanged(); }))}}));
    for (auto k : d.added) say("  + " + cat_.tr("case.compare.added", {{"host", label(views[1].hosts[k])}}));
    for (auto i : d.missing) say("  - " + cat_.tr("case.compare.missing", {{"host", label(views[0].hosts[i])}}));
    for (const auto& m : d.matched) {
      std::string host = label(views[1].hosts[m.after]);
      if (m.addressChanged) say("  ~ " + cat_.tr("case.compare.moved", {{"before", views[0].hosts[m.before].address.str()}, {"host", host}}));
      for (const auto& p : m.opened)
        say("  ~ " + cat_.tr(p.proven ? "case.compare.opened" : "case.compare.opened_maybe", {{"host", host}, {"port", std::to_string(p.port)}}));
      for (const auto& p : m.closed)
        say("  ~ " + cat_.tr(p.proven ? "case.compare.closed" : "case.compare.not_seen", {{"host", host}, {"port", std::to_string(p.port)}}));
      for (const auto& c : m.changed)
        say("  ~ " + cat_.tr("case.compare.changed", {{"host", host}, {"port", std::to_string(c.port)},
                                                       {"before", c.before.product + " " + c.before.version},
                                                       {"after", c.after.product + " " + c.after.version}}));
      if (m.confidence != faina::Confidence::High && !m.unchanged())
        say("    " + cat_.tr("case.compare.uncertain", {{"host", host}, {"basis", cat_.tr(std::string("case.basis.") + faina::matchBasisId(m.basis))}}));
    }
    if (d.empty()) say(cat_.tr("case.compare.nothing"));
    for (const auto& n : d.notes) say(cat_.tr(n));
    return 0;
  }

  int signatures() {
    std::string dir = a_.positional.size() > 2 ? a_.positional[2] : findDir(a_, "data", "data/signatures", exe_);
    auto db = faina::SignatureDb::loadDirectory(dir);
    if (!db) return fail(db.error());
    say(cat_.tr("cli.signatures.ok", {{"signatures", std::to_string(db->signatures().size())},
                                      {"ports", std::to_string(db->ports().size())}}));
    return 0;
  }
};

}  // namespace

int main(int argc, char** argv) {
  std::signal(SIGINT, onSigint);
  std::signal(SIGPIPE, SIG_IGN);
  Cli cli(parseArgs(argc, argv), exeDir(argv[0]));
  return cli.run();
}
