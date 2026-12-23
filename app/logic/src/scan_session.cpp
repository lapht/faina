// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/scan_session.hpp"

#include <algorithm>
#include <chrono>
#include <map>
#include <thread>

#include "faina/http.hpp"
#include "faina/scan.hpp"
#include "faina/signatures.hpp"
#include "faina/text.hpp"
#include "faina/tls.hpp"

namespace faina::app {

std::optional<Severity> HostResult::worst() const {
  std::optional<Severity> w;
  for (const auto& f : findings)
    if (!w || f.severity > *w) w = f.severity;
  return w;
}

const ServiceInfo* HostResult::serviceAt(std::uint16_t port) const {
  for (const auto& s : services)
    if (s.port == port) return &s;
  return nullptr;
}

const char* scanStateId(ScanState s) {
  switch (s) {
    case ScanState::Idle: return "idle";
    case ScanState::Running: return "running";
    case ScanState::Done: return "done";
    case ScanState::Stopped: return "stopped";
    case ScanState::NetworkLost: return "network_lost";
    case ScanState::Interrupted: return "interrupted";
    case ScanState::Failed: return "failed";
  }
  return "idle";
}

const char* scanStepId(ScanStep s) {
  switch (s) {
    case ScanStep::Discovery: return "discovery";
    case ScanStep::Ports: return "ports";
    case ScanStep::Identify: return "identify";
    case ScanStep::Web: return "web";
    case ScanStep::Finished: return "finished";
  }
  return "discovery";
}

std::optional<Ipv4> findingAddress(const Finding& f) {
  auto colon = f.target.find(':');
  return Ipv4::parse(colon == std::string::npos ? f.target : f.target.substr(0, colon));
}

namespace {

bool hasPort(const HostResult& h, std::initializer_list<std::uint16_t> ports) {
  for (const auto& p : h.openPorts)
    for (auto q : ports)
      if (p.port == q) return true;
  return false;
}

bool hasService(const HostResult& h, std::initializer_list<const char*> needles) {
  for (const auto& s : h.host.services)
    for (const char* n : needles)
      if (s.find(n) != std::string::npos) return true;
  std::string t = h.host.ssdpType + " " + h.host.ssdpServer;
  for (const char* n : needles)
    if (t.find(n) != std::string::npos) return true;
  return false;
}

std::string displayName(const DiscoveredHost& h) {
  for (const auto& n : h.names) {
    std::string s = n;
    if (s.size() > 6 && s.compare(s.size() - 6, 6, ".local") == 0) s.resize(s.size() - 6);
    if (!s.empty() && s.find('_') == std::string::npos) return sanitizeForDisplay(s, 48);
  }
  return {};
}

int severityRank(Severity s) { return static_cast<int>(s); }

}  // namespace

// Apple hardware from the mDNS TXT "model" (#76): Mac*, MacBook*, iMac* are computers;
// AppleTV* and AudioAccessory* (HomePod) are TVs and speakers. "" for anything else.
std::string kindFromModel(const std::string& model) {
  auto starts = [&](const char* p) { return model.rfind(p, 0) == 0; };
  if (starts("AppleTV") || starts("AudioAccessory")) return "tv";
  if (starts("Mac") || starts("iMac")) return "pc";
  return {};
}

// Rules in order, first match wins. An Apple model name decides first (a Mac can also
// share a printer or receive AirPlay). File sharing and remote login are checked before
// the media signals, because AirPlay and RTSP are also announced by computers and NAS
// (#76): AirPlay alone is a TV or speaker, AirPlay next to a file share or a remote
// login is a computer; RTSP next to a file share is a NAS.
std::string guessHostKind(const HostResult& h, const std::optional<Ipv4>& gateway) {
  if (gateway && h.host.address == *gateway) return "router";
  if (std::string k = kindFromModel(h.host.model); !k.empty()) return k;
  if (hasService(h, {"_ipp", "_printer", "_pdl-datastream", "Printer"}) || hasPort(h, {631, 9100, 515})) return "printer";
  const bool airplay = hasService(h, {"_airplay", "_raop"});
  const bool media = airplay || hasService(h, {"_googlecast", "MediaRenderer"});
  // 5000 is also the AirPlay receiver port of recent Macs, so 445 + 5000 is a NAS only
  // without AirPlay.
  const bool nasPorts = hasPort(h, {445}) && hasPort(h, {5000, 5001}) && !airplay;
  const bool fileShare = hasService(h, {"_smb", "_afpovertcp", "_nfs"}) || hasPort(h, {445});
  const bool remoteLogin = hasPort(h, {22, 3389, 5900}) || hasService(h, {"_ssh", "_sftp-ssh", "_rfb"});
  if (nasPorts || hasService(h, {"_nfs"})) return "nas";
  if (airplay && (fileShare || remoteLogin)) return "pc";
  if (!media && hasService(h, {"_smb", "_afpovertcp"})) return "nas";
  if (media) return "tv";
  if (hasPort(h, {554}) || hasService(h, {"_rtsp"})) return "camera";
  if (hasService(h, {"_companion-link", "_apple-mobdev"})) return "phone";
  if (hasPort(h, {1883, 8883}) || hasService(h, {"_hap", "_matter"})) return "iot";
  if (remoteLogin || hasPort(h, {445})) return "pc";
  return "unknown";
}

Reliability findingReliability(const Finding& f, const HostResult& host) {
  Reliability r;
  if (f.id.rfind("http_", 0) == 0 || f.id.rfind("tls_", 0) == 0 || f.id == "clock_unreliable" || f.id == "upnp_present" ||
      f.id == "mdns_services") {
    r.level = Confidence::High;
    r.reason = "app.reliability.response";
    return r;
  }
  std::string port = paramValue(f.params, "port");
  const ServiceInfo* s = nullptr;
  if (!port.empty()) {
    try {
      s = host.serviceAt(static_cast<std::uint16_t>(std::stoi(port)));
    } catch (...) {
      s = nullptr;
    }
  }
  if (s && !s->signatureId.empty()) {
    r.level = s->confidence;
    r.reason = "app.reliability.signature";
  } else {
    r.level = Confidence::Low;
    r.reason = "app.reliability.port";
  }
  return r;
}

ScanSession::ScanSession(Platform& platform, std::function<bool()> networkUp)
    : platform_(platform), networkUp_(std::move(networkUp)) {}

ScanSession::~ScanSession() {
  stop(StopReason::Exit);
  worker_.join();
  watch_.join();
}

bool ScanSession::start(const ScanConfig& config) {
  if (running_.load() || worker_.joinable() || watch_.joinable()) return false;
  config_ = config;
  if (config_.ports.empty()) config_.ports = quickPorts();
  {
    std::lock_guard<std::mutex> lock(mu_);
    snap_ = ScanSnapshot{};
    portsProbed_ = 0;
    snap_.state = ScanState::Running;
    snap_.network = config_.network;
  }
  startedMs_ = lastNetCheckMs_ = platform_.monotonicMs();
  startedUnix_ = platform_.wallClockUnix();
  running_ = true;
  if (!worker_.start([this] { run(); })) {
    running_ = false;
    std::lock_guard<std::mutex> lock(mu_);
    snap_.state = ScanState::Failed;
    snap_.error = {"error.thread", {}};
    return false;
  }
  // Without the watch thread the resume message still stops the scan.
  watch_.start([this] { watch(); }, 64 * 1024);
  return true;
}

void ScanSession::watch() {
  SleepDetector sleep(config_.sleepJumpMs, config_.sleepGapMs);
  sleep.reset(platform_.monotonicMs(), platform_.wallClockUnix());
  while (running_.load() && !cancel_.cancelled()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(config_.sleepCheckMs));
    if (sleep.slept(platform_.monotonicMs(), platform_.wallClockUnix())) {
      stopForSleep("note.sleep_clock");
      return;
    }
  }
}

void ScanSession::stop(StopReason reason) {
  if (reason == StopReason::Suspended) return stopForSleep("note.sleep_resume");
  int expected = -1;
  stopReason_.compare_exchange_strong(expected, static_cast<int>(reason));
  cancel_.cancel();
}

void ScanSession::stopForSleep(const char* note) {
  int expected = -1;
  if (stopReason_.compare_exchange_strong(expected, static_cast<int>(StopReason::Suspended))) sleepNote_ = note;
  cancel_.cancel();
}

void ScanSession::wait() { worker_.join(); }

ScanSnapshot ScanSession::snapshot() const {
  std::lock_guard<std::mutex> lock(mu_);
  ScanSnapshot s = snap_;
  if (running_.load()) s.elapsedMs = platform_.monotonicMs() - startedMs_;
  return s;
}

void ScanSession::setStep(ScanStep step, std::size_t total) {
  std::lock_guard<std::mutex> lock(mu_);
  snap_.step = step;
  snap_.done = 0;
  snap_.total = total;
}

bool ScanSession::checkNetwork() {
  std::uint64_t now = platform_.monotonicMs();
  if (now - lastNetCheckMs_ < static_cast<std::uint64_t>(config_.networkCheckIntervalMs)) return true;
  lastNetCheckMs_ = now;
  if (networkUp_ && !networkUp_()) {
    stop(StopReason::NetworkLost);
    return false;
  }
  return true;
}

void ScanSession::run() {
  auto progress = [this](const char*, std::size_t done, std::size_t total) {
    {
      std::lock_guard<std::mutex> lock(mu_);
      snap_.done = done;
      snap_.total = total;
    }
    checkNetwork();
  };
  std::map<std::uint32_t, HostResult> hosts;
  auto publish = [&]() {
    std::vector<HostResult> v;
    for (auto& kv : hosts) v.push_back(kv.second);
    std::lock_guard<std::mutex> lock(mu_);
    snap_.hosts = std::move(v);
  };

  // 1. Discovery
  setStep(ScanStep::Discovery, config_.network.hosts().size());
  DiscoveryOptions d;
  d.network = config_.network;
  d.useIcmp = config_.useIcmp;
  d.useMdns = config_.useMdns;
  d.useSsdp = config_.useSsdp;
  d.engine = config_.pace.discovery;
  d.mdns = config_.mdns;
  d.ssdp = config_.ssdp;
  if (networkUp_ && !networkUp_()) stop(StopReason::NetworkLost);
  DiscoveryReport disc;
  if (!cancel_.cancelled()) disc = discoverHosts(platform_, d, &cancel_, progress);
  {
    std::lock_guard<std::mutex> lock(mu_);
    snap_.notes = disc.notes;
  }
  for (const auto& h : disc.hosts) {
    HostResult& r = hosts[h.address.value];
    r.host = h;
    r.name = displayName(h);
    r.kind = guessHostKind(r, config_.gateway);
  }
  for (const auto& f : disc.findings)
    if (auto a = findingAddress(f); a && hosts.count(a->value)) hosts[a->value].findings.push_back(f);
  publish();

  // 2. Ports
  std::vector<Ipv4> addrs;
  for (const auto& kv : hosts) addrs.push_back(kv.second.host.address);
  std::vector<PortResult> open;
  if (!cancel_.cancelled() && !addrs.empty()) {
    setStep(ScanStep::Ports, addrs.size() * config_.ports.size());
    ScanOptions so;
    so.engine = config_.pace.ports;
    so.connectTimeoutMs = config_.pace.connectTimeoutMs;
    for (const auto& p : scanPorts(platform_, addrs, config_.ports, so, &cancel_, progress))
      if (p.state == TcpState::Open) {
        open.push_back(p);
        hosts[p.address.value].openPorts.push_back(p);
      }
    {
      std::lock_guard<std::mutex> lock(mu_);
      portsProbed_ = snap_.done;  // what the scan reached, also when stopped (#29 compares it)
    }
    for (auto& kv : hosts) kv.second.kind = guessHostKind(kv.second, config_.gateway);
    publish();
  }

  // 3. Identification
  std::vector<ServiceInfo> services;
  if (!cancel_.cancelled() && !open.empty()) {
    setStep(ScanStep::Identify, open.size());
    auto db = SignatureDb::loadDirectory(config_.signaturesDir);
    if (!db) {
      std::lock_guard<std::mutex> lock(mu_);
      snap_.notes.push_back(db.error());
    } else {
      IdentifyOptions io;
      io.engine = config_.pace.identify;
      services = identifyServices(platform_, open, *db, io, &cancel_, progress);
      for (const auto& s : services) hosts[s.address.value].services.push_back(s);
      for (const auto& f : serviceFindings(services))
        if (auto a = findingAddress(f); a && hosts.count(a->value)) hosts[a->value].findings.push_back(f);
      publish();
    }
  }

  // 4. HTTP and TLS checks on web services
  if (!cancel_.cancelled() && config_.webChecks) {
    std::vector<const ServiceInfo*> web;
    for (const auto& s : services) {
      if (s.service != "http" && !s.tls) continue;
      if (web.size() < config_.maxWebTargets) {
        web.push_back(&s);
      } else if (s.tls) {
        // Not checked, but not silently: the trust ledger and the report say why (#93).
        TlsTargetReport tr;
        tr.target = s.address.str() + ":" + std::to_string(s.port);
        tr.skipped = "limit";
        hosts[s.address.value].tls.push_back(std::move(tr));
      }
    }
    setStep(ScanStep::Web, web.size());
    std::size_t done = 0;
    for (const ServiceInfo* s : web) {
      HostResult& h = hosts[s->address.value];
      std::string target = s->address.str() + ":" + std::to_string(s->port);
      if (cancel_.cancelled() || !checkNetwork()) {
        for (std::size_t k = done; k < web.size(); ++k)
          if (web[k]->tls) {
            TlsTargetReport tr;
            tr.target = web[k]->address.str() + ":" + std::to_string(web[k]->port);
            tr.skipped = "cancelled";
            hosts[web[k]->address.value].tls.push_back(std::move(tr));
          }
        break;
      }
      if (s->service == "http") {
        HttpTarget t;
        t.address = s->address;
        t.port = s->port;
        t.tls = s->tls;
        t.host = s->address.str();
        HttpReport rep = checkHttp(platform_, t);
        for (const auto& f : rep.findings) h.findings.push_back(f);
        h.http.push_back({target, std::move(rep)});
      }
      if (s->tls) {
        TlsTargetReport tr;
        tr.target = target;
        // The certificate first, with the same single connection as a trust ledger
        // check, then the version probes (several quick handshakes that a small router
        // may still be busy with). A failed read is tried once more after a pause.
        TlsCertOptions co;
        co.caBundlePath = config_.caBundlePath;
        for (int attempt = 1; attempt <= 2 && !cancel_.cancelled(); ++attempt) {
          if (attempt == 2) {
            for (int waited = 0; waited < config_.tlsRetryPauseMs && !cancel_.cancelled(); waited += 50)
              std::this_thread::sleep_for(std::chrono::milliseconds(50));
            if (cancel_.cancelled()) break;
          }
          tr.certificate = inspectCertificate(platform_, s->address, s->port, s->address.str(), "", co);
          tr.certificateAttempts = attempt;
          if (tr.certificate->handshakeOk && !tr.certificate->chain.empty()) break;
        }
        if (tr.certificate)
          for (const auto& f : certificateFindings(*tr.certificate, target)) h.findings.push_back(f);
        else
          tr.skipped = "cancelled";
        if (!cancel_.cancelled()) {
          TlsProbeOptions po;
          po.engine = config_.pace.identify;
          tr.versions = probeTlsVersions(platform_, s->address, s->port, "", po, &cancel_);
        }
        for (const auto& f : versionFindings(tr.versions, target)) h.findings.push_back(f);
        h.tls.push_back(std::move(tr));
      }
      progress("phase.web", ++done, web.size());
    }
  }

  for (auto& kv : hosts)
    std::stable_sort(kv.second.findings.begin(), kv.second.findings.end(),
                     [](const Finding& a, const Finding& b) { return severityRank(a.severity) > severityRank(b.severity); });
  publish();
  {
    std::lock_guard<std::mutex> lock(mu_);
    snap_.step = ScanStep::Finished;
    if (const char* n = sleepNote_.load()) snap_.notes.push_back({n, {}});
    snap_.elapsedMs = platform_.monotonicMs() - startedMs_;
    switch (stopReason_.load()) {
      case -1: snap_.state = ScanState::Done; break;
      case static_cast<int>(StopReason::NetworkLost): snap_.state = ScanState::NetworkLost; break;
      case static_cast<int>(StopReason::Suspended): snap_.state = ScanState::Interrupted; break;
      default: snap_.state = ScanState::Stopped; break;
    }
  }
  running_ = false;
}

Report ScanSession::report() const {
  ScanSnapshot s = snapshot();
  Report r;
  r.meta.command = "app-scan";
  r.meta.target = s.network.str();
  r.meta.platform = platform_.name();
  r.meta.startedAt = startedUnix_;
  r.meta.clockPlausible = isClockPlausible(startedUnix_);
  r.notes = s.notes;
  r.cancelled = s.state != ScanState::Done;
  DiscoveryReport d;
  d.network = s.network;
  for (const auto& h : s.hosts) {
    d.hosts.push_back(h.host);
    for (const auto& p : h.openPorts) r.ports.push_back(p);
    for (const auto& sv : h.services) r.services.push_back(sv);
    for (const auto& x : h.http) r.http.push_back(x);
    for (const auto& x : h.tls) r.tls.push_back(x);
    for (const auto& f : h.findings) r.findings.push_back(f);
  }
  r.discovery = std::move(d);
  {
    std::lock_guard<std::mutex> lock(mu_);
    r.portsProbed = portsProbed_;
  }
  return r;
}

}  // namespace faina::app
