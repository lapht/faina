// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A network scan running on a worker thread, so the UI never waits on the network
// (the engine, getaddrinfo and the TLS client all block). The UI polls snapshot().
//
// Steps: host discovery -> port scan of the hosts found -> service identification ->
// HTTP and TLS checks on web services. Each step can be stopped: by the user, when the
// network disappears (checked about once a second), when the console goes to sleep,
// or when the app closes (the destructor stops and joins).

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "faina/app/pace.hpp"
#include "faina/app/thread.hpp"
#include "faina/discovery.hpp"
#include "faina/report.hpp"

namespace faina::app {

struct HostResult {
  DiscoveredHost host;
  std::vector<PortResult> openPorts;
  std::vector<ServiceInfo> services;
  std::vector<HttpTargetReport> http;
  std::vector<TlsTargetReport> tls;
  std::vector<Finding> findings;  // most severe first
  std::string kind = "unknown";   // icon: router, pc, phone, printer, tv, iot, camera, nas, unknown
  std::string name;               // from mDNS or SSDP, sanitized; may be empty

  std::optional<Severity> worst() const;
  const ServiceInfo* serviceAt(std::uint16_t port) const;
};

enum class ScanState { Idle, Running, Done, Stopped, NetworkLost, Interrupted, Failed };
const char* scanStateId(ScanState s);  // "idle", "running", "done", "stopped", "network_lost", "interrupted", "failed"

enum class ScanStep { Discovery, Ports, Identify, Web, Finished };
const char* scanStepId(ScanStep s);  // "discovery", "ports", "identify", "web", "finished"

struct ScanSnapshot {
  ScanState state = ScanState::Idle;
  ScanStep step = ScanStep::Discovery;
  std::size_t done = 0, total = 0;  // units of the current step
  Cidr network;
  std::vector<HostResult> hosts;    // sorted by address
  std::vector<Message> notes;
  Message error;                    // when Failed
  std::uint64_t elapsedMs = 0;
};

struct ScanConfig {
  Cidr network;
  std::optional<Ipv4> gateway;          // marks the router
  std::vector<std::uint16_t> ports;     // empty: quickPorts()
  PaceOptions pace = paceOptions(Pace::Normal, false);
  std::string signaturesDir;
  std::string caBundlePath;
  bool webChecks = true;
  std::size_t maxWebTargets = 24;
  // Discovery tweaks (tests point mDNS/SSDP at local fake servers).
  bool useIcmp = true, useMdns = true, useSsdp = true;
  MdnsOptions mdns;
  SsdpOptions ssdp;
  int networkCheckIntervalMs = 1000;
};

class ScanSession {
 public:
  // `networkUp` is called from the worker thread about once a second; returning false
  // stops the scan with ScanState::NetworkLost.
  ScanSession(Platform& platform, std::function<bool()> networkUp);
  ~ScanSession();
  ScanSession(const ScanSession&) = delete;
  ScanSession& operator=(const ScanSession&) = delete;

  bool start(const ScanConfig& config);
  enum class StopReason { User, NetworkLost, Suspended, Exit };
  void stop(StopReason reason);
  bool running() const { return running_.load(); }
  ScanSnapshot snapshot() const;
  Report report() const;  // JSON export (report.hpp), call after the scan ended
  void wait();            // joins the worker (tests)

 private:
  void run();
  void setStep(ScanStep step, std::size_t total);
  bool checkNetwork();

  Platform& platform_;
  std::function<bool()> networkUp_;
  ScanConfig config_;
  CancelToken cancel_;
  std::atomic<bool> running_{false};
  std::atomic<int> stopReason_{-1};
  std::uint64_t startedMs_ = 0, lastNetCheckMs_ = 0;
  std::int64_t startedUnix_ = 0;
  mutable std::mutex mu_;
  ScanSnapshot snap_;
  Worker worker_;
};

// Icon/category guess from what the host exposes (address == gateway: router).
std::string guessHostKind(const HostResult& h, const std::optional<Ipv4>& gateway);

// How sure Faina is about a finding: "high" (seen in the host's own response),
// "medium" or "low" (service guessed from the port or a partial signature).
struct Reliability {
  Confidence level = Confidence::Low;
  std::string reason;  // i18n id: app.reliability.response / signature / port
};
Reliability findingReliability(const Finding& f, const HostResult& host);

// Address part of a finding target "a.b.c.d:port" (or "a.b.c.d").
std::optional<Ipv4> findingAddress(const Finding& f);

}  // namespace faina::app
