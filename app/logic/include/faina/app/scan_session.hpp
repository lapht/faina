// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A network scan running on a worker thread, so the UI never waits on the network
// (the engine, getaddrinfo and the TLS client all block). The UI polls snapshot().
//
// Steps: host discovery -> port scan of the hosts found -> service identification ->
// HTTP and TLS checks on web services. Each step can be stopped: by the user, when the
// network disappears (checked about once a second), when the console goes to sleep
// (the system's resume message, or a jump of the clocks seen by a watch thread, #75),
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
  int tlsRetryPauseMs = 1500;  // before the second try at reading a certificate
  // Discovery tweaks (tests point mDNS/SSDP at local fake servers).
  bool useIcmp = true, useMdns = true, useSsdp = true;
  MdnsOptions mdns;
  SsdpOptions ssdp;
  int networkCheckIntervalMs = 1000;
  // Sleep detection (#75): the watch thread looks at the clocks every sleepCheckMs.
  int sleepCheckMs = 250;
  int sleepJumpMs = 10000;  // wall clock ahead of the monotonic clock by more than this
  int sleepGapMs = 10000;   // or the monotonic clock moved this much between two looks
};

// Tells whether the process was asleep between two looks at the clocks (#75). On a
// console the monotonic clock may stop during sleep while the wall clock goes on, or
// keep going while no thread runs; either way a look comes much later than expected.
// A backward or small change of the wall clock is not sleep.
class SleepDetector {
 public:
  SleepDetector(std::int64_t jumpMs, std::int64_t gapMs) : jumpMs_(jumpMs), gapMs_(gapMs) {}
  void reset(std::uint64_t monoMs, std::int64_t wallUnix) {
    mono_ = monoMs;
    wall_ = wallUnix;
  }
  // Compares with the previous look and remembers this one.
  bool slept(std::uint64_t monoMs, std::int64_t wallUnix) {
    std::int64_t dMono = static_cast<std::int64_t>(monoMs - mono_);
    std::int64_t dWall = (wallUnix - wall_) * 1000;
    reset(monoMs, wallUnix);
    return dMono > gapMs_ || dWall - dMono > jumpMs_;
  }

 private:
  std::int64_t jumpMs_, gapMs_;
  std::uint64_t mono_ = 0;
  std::int64_t wall_ = 0;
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
  void stopForSleep(const char* note);  // note.sleep_resume or note.sleep_clock
  void watch();  // watch thread: stops the scan as Suspended when the clocks jump
  void setStep(ScanStep step, std::size_t total);
  bool checkNetwork();

  Platform& platform_;
  std::function<bool()> networkUp_;
  ScanConfig config_;
  CancelToken cancel_;
  std::atomic<bool> running_{false};
  std::atomic<int> stopReason_{-1};
  std::atomic<const char*> sleepNote_{nullptr};  // how the sleep was noticed, for the notes
  std::uint64_t startedMs_ = 0, lastNetCheckMs_ = 0;
  std::int64_t startedUnix_ = 0;
  mutable std::mutex mu_;
  ScanSnapshot snap_;
  std::size_t portsProbed_ = 0;  // port probes made (report ports.probed)
  Worker worker_;
  Worker watch_;
};

// "pc" or "tv" from an Apple mDNS model ("MacBookAir10,1", "AppleTV6,2"); "" otherwise.
std::string kindFromModel(const std::string& model);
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
