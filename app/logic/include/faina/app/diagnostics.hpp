// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Diagnostics: manual tests of what the console really allows. Each test starts only
// when the user asks, writes every step to diagnostics/log.txt (flushed to the card
// before the step runs, so a crash shows where it happened), and ends with a status
// and an error code. The saved report contains no SSID, MAC, IP address, serial
// number or NFC tag content: everything is passed through redact().

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "faina/discovery.hpp"
#include "faina/engine.hpp"
#include "faina/ipv4.hpp"
#include "faina/message.hpp"
#include "faina/platform.hpp"

namespace faina::app {

enum class DiagStatus { NotRun, Running, Passed, Failed, Inconclusive, NotImplemented, Cancelled };
const char* diagStatusId(DiagStatus s);  // "not_run", "running", "passed", "failed", "inconclusive", "not_implemented", "cancelled"

struct DiagResult {
  DiagStatus status = DiagStatus::NotRun;
  std::string code;            // error code as shown ("errno 111", "0x0000D401"); empty if none
  std::vector<Message> lines;  // details, ids under "diag." with params
};

// The order and ids of the tests (resources/i18n/<locale>/diag.json has their texts).
const std::vector<std::string>& diagnosticIds();  // network, tcp, ping, multicast, tls, raw, nfc, bluetooth, usb, system

// Step log on the SD card.
class DiagLog {
 public:
  explicit DiagLog(std::string path, Platform* platform = nullptr) : path_(std::move(path)), platform_(platform) {}
  // Writes "<ms> <test>: <step>" and forces it to the card. Text is redacted.
  void step(const std::string& test, const std::string& text);
  const std::string& path() const { return path_; }

 private:
  std::string path_;
  Platform* platform_;
};

// Replaces IPv4 addresses with "<ip>" and MAC addresses with "<mac>".
std::string redact(const std::string& text);

std::string resultCode(int errnoValue);       // "errno 111"
std::string resultCodeHex(std::uint32_t rc);  // "0x0000D401"

// ---- tests that only need the engine (same code on PC and Switch) ----

// TCP: can the engine tell open, closed and silent apart? Probes common ports on the
// target (one should be open), ports 1 and 9 (almost always closed) and
// 192.0.2.1:80 (TEST-NET-1, RFC 5737: never answers). Reports SO_ERROR for each.
// Failed if every closed probe looks open (the scan would report everything as open),
// whatever the silent address does. Inconclusive if only some do, or if nothing is
// refused. For every probe that looks open, a separate connection checks
// getpeername() as an independent hint ("tcp_peer" lines); it does not change the
// verdict.
struct TcpProbePlan {
  Ipv4 target;
  std::vector<std::uint16_t> openCandidates{80, 443, 53, 22, 8080, 8443, 445, 5000};
  std::vector<std::uint16_t> closedCandidates{1, 9};
  std::optional<Ipv4> silentAddress = Ipv4{0xC0000201u};  // 192.0.2.1
  std::uint16_t silentPort = 80;
  int timeoutMs = 2000;
};
DiagResult diagTcp(Platform& platform, const TcpProbePlan& plan, DiagLog& log, const CancelToken* cancel);
// The verdict of diagTcp from the engine outcomes (in plan order: open, closed, silent).
// Sets status, code and the explanation lines.
void decideTcp(const TcpProbePlan& plan, const std::vector<TcpOutcome>& outcomes, DiagResult& r);

// ICMP echo to the gateway through the platform's ICMP socket (bsd:u raw ICMP on Switch).
DiagResult diagPing(Platform& platform, Ipv4 gateway, DiagLog& log, const CancelToken* cancel);

// One mDNS query and one SSDP search: did sending work, how many answers came back.
// No answer is not an error: many networks filter multicast.
struct MulticastPlan {
  Endpoint mdns{Ipv4{0xE00000FBu}, 5353};
  Endpoint ssdp{Ipv4{0xEFFFFFFAu}, 1900};
  int listenMs = 2000;
};
DiagResult diagMulticast(Platform& platform, const MulticastPlan& plan, DiagLog& log, const CancelToken* cancel);

// mbedTLS version, clock plausibility, TLS handshake with a device chosen by the user.
DiagResult diagTls(Platform& platform, Ipv4 address, std::uint16_t port, const std::string& caBundlePath, DiagLog& log);

// Network: compare the console's own view (nifm) with what the engine will scan.
struct NetView {
  bool ok = false;
  std::string code;  // nifm result when !ok
  Ipv4 address, netmask, gateway;
};
DiagResult diagNetwork(const NetView& nifm, const std::optional<Cidr>& engineNetwork, const std::string& launchMode,
                       int bsdSessions, DiagLog& log);

// ---- report ----
struct DiagReportMeta {
  std::string appVersion, commit, platform, launchMode, firmware, atmosphere, mbedtls;
  std::int64_t createdAt = 0;
};
std::string diagnosticsReportJson(const DiagReportMeta& meta, const std::vector<std::pair<std::string, DiagResult>>& results);
// Writes diagnostics/report-<UTC time>.json under dataDir; returns the path or empty.
std::string saveDiagnosticsReport(const std::string& dataDir, const DiagReportMeta& meta,
                                  const std::vector<std::pair<std::string, DiagResult>>& results);

}  // namespace faina::app
