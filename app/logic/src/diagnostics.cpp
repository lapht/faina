// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/diagnostics.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <nlohmann/json.hpp>

#include "faina/app/storage.hpp"
#include "faina/discovery.hpp"
#include "faina/engine.hpp"
#include "faina/text.hpp"
#include "faina/tls.hpp"

namespace faina::app {

const char* diagStatusId(DiagStatus s) {
  switch (s) {
    case DiagStatus::NotRun: return "not_run";
    case DiagStatus::Running: return "running";
    case DiagStatus::Passed: return "passed";
    case DiagStatus::Failed: return "failed";
    case DiagStatus::Inconclusive: return "inconclusive";
    case DiagStatus::NotImplemented: return "not_implemented";
    case DiagStatus::Cancelled: return "cancelled";
  }
  return "not_run";
}

const std::vector<std::string>& diagnosticIds() {
  static const std::vector<std::string> ids = {"network", "tcp", "ping", "multicast", "tls",
                                               "raw", "nfc", "bluetooth", "usb", "system"};
  return ids;
}

namespace {

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isHex(char c) { return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

// Length of a dotted quad starting at i (0 if none).
std::size_t ipv4At(const std::string& s, std::size_t i) {
  if (i > 0 && (isDigit(s[i - 1]) || s[i - 1] == '.')) return 0;
  std::size_t j = i;
  for (int part = 0; part < 4; ++part) {
    std::size_t start = j;
    while (j < s.size() && isDigit(s[j]) && j - start < 3) ++j;
    if (j == start) return 0;
    if (part < 3) {
      if (j >= s.size() || s[j] != '.') return 0;
      ++j;
    }
  }
  if (j < s.size() && (isDigit(s[j]) || (s[j] == '.' && j + 1 < s.size() && isDigit(s[j + 1])))) return 0;
  return j - i;
}

// Length of "xx:xx:xx:xx:xx:xx" (or with '-') starting at i (0 if none).
std::size_t macAt(const std::string& s, std::size_t i) {
  if (i + 17 > s.size()) return 0;
  if (i > 0 && isHex(s[i - 1])) return 0;
  char sep = s[i + 2];
  if (sep != ':' && sep != '-') return 0;
  for (std::size_t k = 0; k < 17; ++k) {
    char c = s[i + k];
    if (k % 3 == 2) {
      if (c != sep) return 0;
    } else if (!isHex(c)) {
      return 0;
    }
  }
  if (i + 17 < s.size() && isHex(s[i + 17])) return 0;
  return 17;
}

Message line(const std::string& id, Params p = {}) { return {"diag.line." + id, std::move(p)}; }

}  // namespace

std::string redact(const std::string& text) {
  std::string out;
  for (std::size_t i = 0; i < text.size();) {
    if (std::size_t n = macAt(text, i)) {
      out += "<mac>";
      i += n;
    } else if (std::size_t m = ipv4At(text, i)) {
      out += "<ip>";
      i += m;
    } else {
      out.push_back(text[i++]);
    }
  }
  return out;
}

std::string resultCode(int e) { return "errno " + std::to_string(e); }

std::string resultCodeHex(std::uint32_t rc) {
  char buf[16];
  std::snprintf(buf, sizeof buf, "0x%08X", static_cast<unsigned>(rc));
  return buf;
}

void DiagLog::step(const std::string& test, const std::string& text) {
  std::uint64_t ms = platform_ ? platform_->monotonicMs() : 0;
  appendLineSynced(path_, std::to_string(ms) + " " + test + ": " + redact(text));
}

namespace {

// Independent hint for #12: a second, separate connection to a port the engine saw as
// open, checked with getpeername() instead of SO_ERROR. A socket that is really
// connected has a peer; one whose connection was refused does not (ENOTCONN).
// Deliberately not part of the engine: the verdict still comes from the engine alone.
std::string peerHint(Ipv4 address, std::uint16_t port, int timeoutMs) {
  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return resultCode(errno);
  std::string out;
  if (::fcntl(fd, F_SETFL, O_NONBLOCK) != 0) {
    out = resultCode(errno);
    ::close(fd);
    return out;
  }
  sockaddr_in sa;
  std::memset(&sa, 0, sizeof sa);
  sa.sin_family = AF_INET;
  sa.sin_port = htons(port);
  sa.sin_addr.s_addr = htonl(address.value);
  int rc = ::connect(fd, reinterpret_cast<const sockaddr*>(&sa), sizeof sa);
  if (rc != 0 && errno != EINPROGRESS && errno != EWOULDBLOCK && errno != EAGAIN) {
    out = "connect " + resultCode(errno);
  } else {
    if (rc != 0) {
      pollfd p{fd, POLLOUT, 0};
      int n = ::poll(&p, 1, timeoutMs);
      if (n == 0) out = "timeout";
      else if (n < 0) out = "poll " + resultCode(errno);
    }
    if (out.empty()) {
      sockaddr_in peer;
      socklen_t len = sizeof peer;
      out = ::getpeername(fd, reinterpret_cast<sockaddr*>(&peer), &len) == 0 ? "ok" : resultCode(errno);
    }
  }
  ::close(fd);
  return out;
}

}  // namespace

void decideTcp(const TcpProbePlan& plan, const std::vector<TcpOutcome>& out, DiagResult& r) {
  std::size_t openSeen = 0, closedRefused = 0, closedOpen = 0;
  bool silentOk = !plan.silentAddress, silentOpen = false;
  int firstBadError = 0;
  const std::size_t nOpen = plan.openCandidates.size(), nClosed = plan.closedCandidates.size();
  for (std::size_t i = 0; i < out.size(); ++i) {
    const TcpOutcome& o = out[i];
    bool isClosedProbe = i >= nOpen && i < nOpen + nClosed;
    bool isSilent = plan.silentAddress && i == nOpen + nClosed;
    if (isSilent) {
      silentOk = o.state == TcpState::Timeout || o.state == TcpState::Unreachable;
      silentOpen = o.state == TcpState::Open;
    } else if (isClosedProbe) {
      if (o.state == TcpState::Refused) ++closedRefused;
      if (o.state == TcpState::Open) ++closedOpen;
    } else if (o.state == TcpState::Open) {
      ++openSeen;
    }
    if (o.state == TcpState::Error && !firstBadError) firstBadError = o.sysError;
  }
  if (nClosed > 0 && closedOpen == nClosed) {
    // Every control port "connects": SO_ERROR cannot be trusted, whatever the silent
    // address did (it may time out because nothing answers at all).
    r.status = DiagStatus::Failed;
    r.lines.push_back(line("tcp_all_open"));
  } else if (firstBadError) {
    r.status = DiagStatus::Failed;
    r.code = resultCode(firstBadError);
  } else if (openSeen > 0 && closedRefused > 0 && closedOpen == 0 && silentOk) {
    r.status = DiagStatus::Passed;
  } else {
    r.status = DiagStatus::Inconclusive;
    if (closedOpen > 0) r.lines.push_back(line("tcp_some_closed_open"));
    if (openSeen == 0) r.lines.push_back(line("tcp_no_open"));
    if (closedRefused == 0) r.lines.push_back(line("tcp_no_refused"));
    if (!silentOk) r.lines.push_back(line(silentOpen ? "tcp_silent_answered" : "tcp_silent_refused"));
  }
}

DiagResult diagTcp(Platform& platform, const TcpProbePlan& plan, DiagLog& log, const CancelToken* cancel) {
  DiagResult r;
  std::vector<TcpTask> tasks;
  std::vector<std::string> kinds;
  auto add = [&](Ipv4 a, std::uint16_t p, const char* kind) {
    TcpTask t;
    t.address = a;
    t.port = p;
    t.connectTimeoutMs = plan.timeoutMs;
    tasks.push_back(t);
    kinds.emplace_back(kind);
  };
  for (auto p : plan.openCandidates) add(plan.target, p, "open");
  for (auto p : plan.closedCandidates) add(plan.target, p, "closed");
  if (plan.silentAddress) add(*plan.silentAddress, plan.silentPort, "silent");
  log.step("tcp", "connect to " + std::to_string(tasks.size()) + " endpoints on target " + plan.target.str());
  EngineOptions eo{4, 20};
  auto out = runTcpTasks(platform, tasks, eo, cancel);
  log.step("tcp", "engine returned");
  if (isCancelled(cancel)) {
    r.status = DiagStatus::Cancelled;
    return r;
  }
  for (std::size_t i = 0; i < out.size(); ++i) {
    r.lines.push_back(line("tcp_probe", {{"kind", kinds[i]},
                                         {"port", std::to_string(tasks[i].port)},
                                         {"state", tcpStateId(out[i].state)},
                                         {"so_error", std::to_string(out[i].sysError)}}));
  }
  // getpeername() on every endpoint the engine saw as open, one at a time.
  for (std::size_t i = 0; i < out.size(); ++i) {
    if (out[i].state != TcpState::Open) continue;
    if (isCancelled(cancel)) {
      r.status = DiagStatus::Cancelled;
      return r;
    }
    log.step("tcp", "getpeername check on a " + kinds[i] + " probe, port " + std::to_string(tasks[i].port));
    std::string peer = peerHint(tasks[i].address, tasks[i].port, plan.timeoutMs);
    log.step("tcp", "getpeername: " + peer);
    r.lines.push_back(line("tcp_peer", {{"kind", kinds[i]}, {"port", std::to_string(tasks[i].port)}, {"peer", peer}}));
  }
  decideTcp(plan, out, r);
  log.step("tcp", std::string("status ") + diagStatusId(r.status));
  return r;
}

DiagResult diagPing(Platform& platform, Ipv4 gateway, DiagLog& log, const CancelToken* cancel) {
  DiagResult r;
  log.step("ping", "open ICMP socket and send echo requests");
  PingOptions po;
  po.timeoutMs = 1500;
  auto res = pingSweep(platform, {gateway}, po, cancel);
  log.step("ping", "sweep returned");
  if (!res) {
    r.status = DiagStatus::Failed;
    std::string e = paramValue(res.error().params, "errno");
    r.code = e.empty() ? std::string() : "errno " + e;
    r.lines.push_back(line("ping_socket_failed"));
    return r;
  }
  if (res.value().empty()) {
    r.status = DiagStatus::Inconclusive;
    r.lines.push_back(line("ping_no_reply"));
  } else {
    r.status = DiagStatus::Passed;
    r.lines.push_back(line("ping_reply", {{"ms", std::to_string(res.value().front().rttMs)}}));
  }
  return r;
}

DiagResult diagMulticast(Platform& platform, const MulticastPlan& plan, DiagLog& log, const CancelToken* cancel) {
  DiagResult r;
  UdpExchangeStats ms, ss;
  MdnsOptions mo;
  mo.destination = plan.mdns;
  mo.listenMs = plan.listenMs;
  log.step("multicast", "send mDNS query");
  auto m = mdnsBrowse(platform, mo, cancel, &ms);
  SsdpOptions so;
  so.destination = plan.ssdp;
  so.listenMs = plan.listenMs;
  log.step("multicast", "send SSDP search");
  auto s = ssdpSearch(platform, so, cancel, &ss);
  log.step("multicast", "done");
  r.lines.push_back(line("mdns", {{"sent", ms.sent ? "1" : "0"}, {"answers", std::to_string(m.size())},
                                   {"packets", std::to_string(ms.packets)}}));
  r.lines.push_back(line("ssdp", {{"sent", ss.sent ? "1" : "0"}, {"answers", std::to_string(s.size())},
                                   {"packets", std::to_string(ss.packets)}}));
  if (isCancelled(cancel)) {
    r.status = DiagStatus::Cancelled;
  } else if (!ms.sent || !ss.sent) {
    r.status = DiagStatus::Failed;
    r.code = resultCode(!ms.sent ? ms.sendError : ss.sendError);
  } else {
    r.status = DiagStatus::Passed;
    if (m.empty() && s.empty()) r.lines.push_back(line("multicast_silent"));
  }
  return r;
}

DiagResult diagTls(Platform& platform, Ipv4 address, std::uint16_t port, const std::string& caBundlePath, DiagLog& log) {
  DiagResult r;
  r.lines.push_back(line("tls_library", {{"version", tlsLibraryVersion()}}));
  std::int64_t now = platform.wallClockUnix();
  bool plausible = isClockPlausible(now);
  char date[32] = "?";
  std::time_t t = static_cast<std::time_t>(now);
  if (std::tm* tm = std::gmtime(&t)) std::strftime(date, sizeof date, "%Y-%m-%d %H:%M UTC", tm);
  r.lines.push_back(line(plausible ? "clock_ok" : "clock_bad", {{"date", date}}));
  // A wrong console clock is the usual reason for Inconclusive here, and the user can fix
  // it: say so whatever the handshake does (#70).
  if (!plausible) r.lines.push_back(line("clock_fix"));
  log.step("tls", "handshake with the chosen device, port " + std::to_string(port));
  TlsCertOptions co;
  co.caBundlePath = caBundlePath;
  CertReport cr = inspectCertificate(platform, address, port, address.str(), "", co);
  log.step("tls", "handshake returned");
  if (!cr.handshakeOk) {
    r.status = DiagStatus::Failed;
    r.code = cr.error;
    r.lines.push_back(line("tls_failed", {{"error", cr.error}}));
    return r;
  }
  r.lines.push_back(line("tls_ok", {{"version", cr.negotiatedVersion}, {"cipher", cr.cipherSuite},
                                     {"trust", chainTrustId(cr.trust)}}));
  r.status = plausible ? DiagStatus::Passed : DiagStatus::Inconclusive;
  return r;
}

DiagResult diagNetwork(const NetView& nifm, const std::optional<Cidr>& engineNetwork, const std::string& launchMode,
                       int bsdSessions, DiagLog& log) {
  DiagResult r;
  log.step("network", "compare nifm with the engine's local network");
  r.lines.push_back(line("launch", {{"mode", launchMode}, {"sessions", std::to_string(bsdSessions)}}));
  if (!nifm.ok) {
    r.status = DiagStatus::Failed;
    r.code = nifm.code;
    r.lines.push_back(line("nifm_failed"));
    return r;
  }
  Cidr own = Cidr::fromAddressMask(nifm.address, nifm.netmask);
  r.lines.push_back(line("nifm", {{"address", nifm.address.str()},
                                   {"prefix", std::to_string(own.prefix)},
                                   {"gateway", nifm.gateway.str()}}));
  if (!engineNetwork) {
    r.status = DiagStatus::Failed;
    r.lines.push_back(line("engine_no_network"));
    return r;
  }
  r.lines.push_back(line("engine", {{"network", engineNetwork->str()}}));
  bool contains = engineNetwork->contains(nifm.address) && engineNetwork->contains(nifm.gateway);
  r.status = contains ? DiagStatus::Passed : DiagStatus::Inconclusive;
  if (!contains) r.lines.push_back(line("network_mismatch"));
  return r;
}

std::string diagnosticsReportJson(const DiagReportMeta& meta, const std::vector<std::pair<std::string, DiagResult>>& results) {
  nlohmann::json j;
  j["schema"] = 1;
  j["app"] = {{"version", meta.appVersion}, {"commit", meta.commit}, {"platform", meta.platform},
              {"launch_mode", meta.launchMode}, {"firmware", redact(meta.firmware)},
              {"atmosphere", redact(meta.atmosphere)}, {"mbedtls", meta.mbedtls}};
  j["created_at"] = meta.createdAt;
  j["note"] = "No SSID, MAC or IP address, serial number or NFC tag content is recorded.";
  nlohmann::json tests = nlohmann::json::array();
  for (const auto& kv : results) {
    nlohmann::json t;
    t["id"] = kv.first;
    t["status"] = diagStatusId(kv.second.status);
    t["code"] = redact(kv.second.code);
    nlohmann::json lines = nlohmann::json::array();
    for (const auto& m : kv.second.lines) {
      nlohmann::json l;
      l["id"] = m.id;
      for (const auto& p : m.params) l["params"][p.first] = redact(p.second);
      lines.push_back(l);
    }
    t["details"] = lines;
    tests.push_back(t);
  }
  j["tests"] = tests;
  return j.dump(2) + "\n";
}

std::string saveDiagnosticsReport(const std::string& dataDir, const DiagReportMeta& meta,
                                  const std::vector<std::pair<std::string, DiagResult>>& results) {
  char name[64];
  std::time_t t = static_cast<std::time_t>(meta.createdAt);
  std::tm* tm = std::gmtime(&t);
  if (tm) std::strftime(name, sizeof name, "report-%Y%m%d-%H%M%S.json", tm);
  else std::snprintf(name, sizeof name, "report-%lld.json", static_cast<long long>(meta.createdAt));
  std::string path = joinPath(joinPath(dataDir, "diagnostics"), name);
  return writeFileAtomic(path, diagnosticsReportJson(meta, results)) ? path : std::string();
}

}  // namespace faina::app
