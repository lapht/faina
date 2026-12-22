// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/scan.hpp"

#include <algorithm>
#include <set>

#include "faina/findings.hpp"
#include "faina/parsers.hpp"
#include "faina/text.hpp"
#include "faina/tls.hpp"
#include "faina/version.hpp"

namespace faina {

const std::vector<std::uint16_t>& quickPorts() {
  static const std::vector<std::uint16_t> ports = {
      21,   22,   23,   25,   53,   80,   81,   110,  111,  135,  139,  143,  389,  443,  445,  465,  515,
      548,  554,  587,  631,  636,  873,  993,  995,  1080, 1433, 1883, 1900, 2049, 2375, 2376, 3000, 3306,
      3389, 5000, 5001, 5432, 5900, 6379, 8000, 8008, 8080, 8081, 8443, 8883, 8888, 9000, 9090, 9100, 11211,
      27017, 32400, 49152, 62078};
  return ports;
}

Result<std::vector<std::uint16_t>> parsePortList(const std::string& spec, std::size_t maxPorts) {
  using R = Result<std::vector<std::uint16_t>>;
  std::set<std::uint16_t> ports;
  std::size_t start = 0;
  if (trim(spec).empty()) return R::fail("error.invalid_port_list", {{"input", spec}});
  while (start <= spec.size()) {
    std::size_t comma = spec.find(',', start);
    std::string item = trim(spec.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
    if (item.empty()) return R::fail("error.invalid_port_list", {{"input", spec}});
    std::size_t dash = item.find('-');
    unsigned long a = 0, b = 0;
    if (dash == std::string::npos) {
      if (!parseUint(item, 65535, a) || a == 0) return R::fail("error.invalid_port_list", {{"input", spec}});
      b = a;
    } else {
      if (!parseUint(trim(item.substr(0, dash)), 65535, a) || !parseUint(trim(item.substr(dash + 1)), 65535, b) || a == 0 ||
          b < a)
        return R::fail("error.invalid_port_list", {{"input", spec}});
    }
    for (unsigned long p = a; p <= b; ++p) {
      ports.insert(static_cast<std::uint16_t>(p));
      if (ports.size() > maxPorts)
        return R::fail("error.too_many_ports", {{"max", std::to_string(maxPorts)}});
    }
    if (comma == std::string::npos) break;
    start = comma + 1;
  }
  return std::vector<std::uint16_t>(ports.begin(), ports.end());
}

std::vector<PortResult> scanPorts(Platform& platform, const std::vector<Ipv4>& hosts,
                                  const std::vector<std::uint16_t>& ports, const ScanOptions& options,
                                  const CancelToken* cancel, const ProgressFn& progress) {
  std::vector<TcpTask> tasks;
  tasks.reserve(hosts.size() * ports.size());
  // Interleave hosts so a single slow host does not stall the pace.
  for (std::uint16_t p : ports) {
    for (Ipv4 h : hosts) {
      TcpTask t;
      t.address = h;
      t.port = p;
      t.connectTimeoutMs = options.connectTimeoutMs;
      tasks.push_back(std::move(t));
    }
  }
  auto res = runTcpTasks(platform, tasks, options.engine, cancel, progress, "phase.portscan");
  std::vector<PortResult> out;
  out.reserve(res.size());
  for (std::size_t i = 0; i < res.size(); ++i)
    out.push_back({tasks[i].address, tasks[i].port, res[i].state, res[i].connectMs});
  std::sort(out.begin(), out.end(), [](const PortResult& a, const PortResult& b) {
    return a.address == b.address ? a.port < b.port : a.address < b.address;
  });
  return out;
}

namespace {

std::string excerpt(const std::string& raw) { return sanitizeForDisplay(raw, 200); }

bool bannerEnough(const std::string& d) { return d.find('\n') != std::string::npos || d.size() >= 256; }

TcpTask makeTask(const PortResult& p, const IdentifyOptions& o, std::string payload, int timeoutMs) {
  TcpTask t;
  t.address = p.address;
  t.port = p.port;
  t.payload = std::move(payload);
  t.maxRead = o.maxBytes;
  t.connectTimeoutMs = o.connectTimeoutMs;
  t.readTimeoutMs = timeoutMs;
  return t;
}

void applyMatch(ServiceInfo& s, const SignatureMatch& m, Probe probe) {
  s.service = m.signature->service;
  s.product = m.signature->product;
  s.version = sanitizeForDisplay(m.version, 64);
  s.confidence = m.signature->confidence;
  s.signatureId = m.signature->id;
  s.evidence.push_back({probeId(probe), excerpt(m.evidence)});
}

}  // namespace

std::vector<ServiceInfo> identifyServices(Platform& platform, const std::vector<PortResult>& open,
                                          const SignatureDb& db, const IdentifyOptions& options,
                                          const CancelToken* cancel, const ProgressFn& progress) {
  std::vector<ServiceInfo> out(open.size());
  std::vector<std::size_t> pending;
  for (std::size_t i = 0; i < open.size(); ++i) {
    out[i].address = open[i].address;
    out[i].port = open[i].port;
    out[i].service = "unknown";
    pending.push_back(i);
  }
  std::size_t steps = open.size() * 3, stepsDone = 0;
  auto report = [&](std::size_t n) {
    stepsDone += n;
    if (progress) progress("phase.identify", std::min(stepsDone, steps), steps);
  };
  if (progress) progress("phase.identify", 0, steps);

  // Round 1: server-speaks-first protocols.
  {
    std::vector<TcpTask> tasks;
    for (std::size_t i : pending) {
      TcpTask t = makeTask(open[i], options, "", options.bannerWaitMs);
      t.complete = bannerEnough;
      tasks.push_back(std::move(t));
    }
    auto res = runTcpTasks(platform, tasks, options.engine, cancel, {}, "phase.identify");
    std::vector<std::size_t> next;
    for (std::size_t k = 0; k < res.size(); ++k) {
      std::size_t i = pending[k];
      if (res[k].state != TcpState::Open || res[k].data.empty()) {
        next.push_back(i);
        continue;
      }
      if (auto m = db.match(Probe::Banner, res[k].data)) {
        applyMatch(out[i], *m, Probe::Banner);
      } else {
        out[i].evidence.push_back({"banner", excerpt(res[k].data)});
        if (const PortHint* hint = db.portHint(open[i].port)) {  // unknown banner on a known port
          out[i].service = hint->service;
          out[i].confidence = Confidence::Low;
        }
      }
    }
    pending.swap(next);
    report(open.size());
  }

  // Rounds 2 and 3: HTTP and TLS, ordered by port hint.
  auto httpRequest = [&](const PortResult& p) {
    std::string host = options.httpHost.empty() ? p.address.str() : options.httpHost;
    return "GET / HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: Faina/" + std::string(version()) +
           "\r\nAccept: */*\r\nConnection: close\r\n\r\n";
  };
  for (int round = 0; round < 2 && !pending.empty() && !isCancelled(cancel); ++round) {
    std::vector<TcpTask> tasks;
    std::vector<Probe> probes;
    for (std::size_t i : pending) {
      const PortHint* hint = db.portHint(open[i].port);
      bool tlsFirst = hint && hint->tls;
      Probe probe = (round == 0) == tlsFirst ? Probe::Tls : Probe::Http;
      probes.push_back(probe);
      if (probe == Probe::Http) {
        TcpTask t = makeTask(open[i], options, httpRequest(open[i]), options.probeTimeoutMs);
        t.complete = [](const std::string& d) { return httpHeadComplete(d); };
        tasks.push_back(std::move(t));
      } else {
        std::uint8_t rnd[64];
        platform.randomBytes(rnd, sizeof rnd);
        TcpTask t = makeTask(open[i], options, buildClientHello(kTls10, kTls13, options.httpHost, rnd), options.probeTimeoutMs);
        t.complete = [](const std::string& d) {
          return parseTlsReply(reinterpret_cast<const std::uint8_t*>(d.data()), d.size()).kind != TlsReplyKind::Incomplete;
        };
        tasks.push_back(std::move(t));
      }
    }
    auto res = runTcpTasks(platform, tasks, options.engine, cancel, {}, "phase.identify");
    std::vector<std::size_t> next;
    for (std::size_t k = 0; k < res.size(); ++k) {
      std::size_t i = pending[k];
      ServiceInfo& s = out[i];
      const std::string& d = res[k].data;
      bool identified = false;
      if (res[k].state == TcpState::Open && !d.empty()) {
        if (probes[k] == Probe::Http) {
          if (auto m = db.match(Probe::Http, d)) {
            applyMatch(s, *m, Probe::Http);
            identified = true;
          } else if (auto head = parseHttpHead(d)) {
            s.service = "http";
            s.confidence = Confidence::Medium;
            s.evidence.push_back({"http", excerpt(d.substr(0, d.find('\n')))});
            identified = true;
          }
        } else {
          TlsReply r = parseTlsReply(reinterpret_cast<const std::uint8_t*>(d.data()), d.size());
          if (r.kind == TlsReplyKind::ServerHello || r.kind == TlsReplyKind::HelloRetryRequest || r.kind == TlsReplyKind::Alert) {
            const PortHint* hint = db.portHint(open[i].port);
            s.service = hint && hint->tls ? hint->service : "tls";
            s.tls = true;
            s.confidence = r.kind == TlsReplyKind::Alert ? Confidence::Medium : Confidence::High;
            std::string ev = r.kind == TlsReplyKind::Alert ? "alert " + std::to_string(r.alertDescription)
                                                            : std::string(tlsVersionId(r.selectedVersion));
            s.evidence.push_back({"tls", ev});
            identified = true;
          }
        }
      }
      if (!identified) next.push_back(i);
    }
    pending.swap(next);
    report(open.size());
  }

  // Whatever is left: fall back to the port number.
  for (std::size_t i : pending) {
    ServiceInfo& s = out[i];
    if (!s.evidence.empty()) continue;  // unmatched banner: keep "unknown" with the evidence
    if (const PortHint* hint = db.portHint(s.port)) {
      s.service = hint->service;
      s.tls = hint->tls;
      s.confidence = Confidence::Low;
      s.evidence.push_back({"port", std::to_string(s.port)});
    }
  }
  if (progress) progress("phase.identify", steps, steps);
  return out;
}

std::vector<Finding> serviceFindings(const std::vector<ServiceInfo>& services) {
  static const std::set<std::string> databases = {"mysql", "postgresql", "redis", "mongodb", "memcached", "elasticsearch", "mssql"};
  std::vector<Finding> out;
  for (const auto& s : services) {
    std::string target = s.address.str() + ":" + std::to_string(s.port);
    std::string port = std::to_string(s.port);
    std::string ev = s.evidence.empty() ? std::string() : s.evidence.front().excerpt;
    if (s.service == "telnet") out.push_back(makeFinding("telnet_open", {{"port", port}}, target, ev));
    else if (s.service == "ftp") out.push_back(makeFinding("ftp_cleartext", {{"port", port}}, target, ev));
    else if (s.service == "rdp" || s.service == "vnc")
      out.push_back(makeFinding("remote_desktop_open", {{"port", port}, {"service", s.service}}, target, ev));
    else if (s.service == "smb") out.push_back(makeFinding("smb_open", {{"port", port}}, target, ev));
    else if (databases.count(s.service))
      out.push_back(makeFinding("database_exposed", {{"port", port}, {"service", s.service}}, target, ev));
    else if (s.service == "docker" && s.confidence == Confidence::High)
      out.push_back(makeFinding("docker_api_open", {{"port", port}}, target, ev));
    else if (s.service == "unknown") out.push_back(makeFinding("unknown_service", {{"port", port}}, target, ev));
    if (!s.product.empty() && !s.version.empty())
      out.push_back(makeFinding("version_disclosed",
                                {{"port", port}, {"service", s.service}, {"product", s.product}, {"version", s.version}},
                                target, ev));
  }
  return out;
}

}  // namespace faina
