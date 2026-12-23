// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Guest Wi-Fi isolation test (#26), a guided experiment in three steps:
//   1. on the main network the user picks reference points (a device and a service that
//      answers, the router's admin page...); Faina checks they answer and saves them;
//   2. the user moves the console to the guest network in the system settings;
//   3. Faina checks that the network really changed and tries the same references.
//   Then, back on the main network, it can confirm that the references are still up.
//
// The experiment is saved to guest-test.json after every step (writeFileAtomic), so it
// survives sleep, a new address and closing the app. No SSID is stored: networks are
// recognised by address, netmask, gateway and DNS servers only.
//
// Results are honest: a reference that answers (even with a refusal) proves the guest
// network can reach it: not isolated. One that does not answer was "not reachable in
// this test", which does not prove isolation (the device may be asleep); if it does not
// answer from the main network either, the result is inconclusive.

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "faina/app/storage.hpp"
#include "faina/engine.hpp"
#include "faina/ipv4.hpp"
#include "faina/message.hpp"

namespace faina::app {

constexpr int kGuestSchemaVersion = 1;
constexpr std::size_t kMaxGuestReferences = 8;

// How Faina recognises a network: no SSID, nothing typed by the user.
struct NetworkFingerprint {
  Ipv4 address, netmask, gateway;
  std::vector<Ipv4> dns;
  Cidr network() const { return Cidr::fromAddressMask(address, netmask); }
};

// Where the current network comes from: the system on the console and on PC, a fake in
// tests. nullopt: no network right now.
class NetworkSource {
 public:
  virtual ~NetworkSource() = default;
  virtual std::optional<NetworkFingerprint> current() = 0;
};

enum class NetworkChange {
  NoNetwork,     // not connected right now
  Same,          // same network as the main one (the address may have changed)
  Different,     // another subnet or another gateway: a different network
  Indistinct,    // same subnet and gateway but other DNS: cannot tell for sure
};
const char* networkChangeId(NetworkChange c);  // "no_network", "same", "different", "indistinct"
NetworkChange compareNetworks(const NetworkFingerprint& main, const std::optional<NetworkFingerprint>& now);

struct GuestReference {
  Ipv4 address;
  std::uint16_t port = 0;
  std::string kind;   // "router_admin", "scan_service", "manual"
  std::string label;  // shown to the user: a service or kind name (sanitized), never an SSID
};

enum class RefOutcome {
  Reachable,     // answered (connected, or refused: the host is there)
  NotReachable,  // no answer within the timeout
  Error,         // could not try (local error, cancelled)
};
const char* refOutcomeId(RefOutcome o);  // "reachable", "not_reachable", "error"

struct RefCheck {
  std::size_t reference = 0;
  RefOutcome outcome = RefOutcome::Error;
  std::string state;  // tcpStateId of the attempt
  std::uint32_t connectMs = 0;
};

enum class GuestPhase {
  Choosing,      // references are being picked on the main network
  WaitingGuest,  // saved: the user should move to the guest network
  Tested,        // tried from the guest network
  Confirmed,     // back on the main network, references checked again
};
const char* guestPhaseId(GuestPhase p);

enum class GuestVerdict {
  None,            // not tested yet
  NotIsolated,     // at least one reference answered from the guest network
  NotReachable,    // none answered in this test (isolation likely, not proven)
  Inconclusive,    // nothing answered and something prevents a conclusion
};
const char* guestVerdictId(GuestVerdict v);  // "none", "not_isolated", "not_reachable", "inconclusive"

struct GuestExperiment {
  GuestPhase phase = GuestPhase::Choosing;
  std::string createdAt;
  NetworkFingerprint main;
  std::vector<GuestReference> references;
  std::optional<NetworkFingerprint> guest;
  NetworkChange guestChange = NetworkChange::Different;
  std::vector<RefCheck> fromGuest;
  std::vector<RefCheck> confirmFromMain;
  std::string testedAt, confirmedAt;

  GuestVerdict verdict() const;
  // Why the verdict is what it is: note ids with params (e.g. a reference offline).
  std::vector<Message> reasons() const;
};

std::string guestToJson(const GuestExperiment& e);
// Errors: error.guest_json, error.guest_invalid{field}, error.guest_newer{version}.
Result<GuestExperiment> guestFromJson(const std::string& text);

std::string guestPath(const std::string& dataDir);
struct LoadedGuest {
  std::optional<GuestExperiment> experiment;  // none saved: nullopt and no error
  Message error;
  Recovered from = Recovered::None;
};
LoadedGuest loadGuest(const std::string& dataDir);
bool saveGuest(const std::string& dataDir, const GuestExperiment& e);
bool deleteGuest(const std::string& dataDir);

// Tries each reference once (one socket at a time). Injected for tests.
using ProbeFn = std::function<TcpOutcome(Ipv4 address, std::uint16_t port, int timeoutMs, const CancelToken* cancel)>;
ProbeFn tcpProbe(Platform& platform);
std::vector<RefCheck> checkReferences(const std::vector<GuestReference>& refs, const ProbeFn& probe, int timeoutMs,
                                      const CancelToken* cancel = nullptr);

// Step results. Each returns a note id when the step cannot be done now, else "".
// Step 1 -> 2: keeps the references that answered from the main network.
std::string saveReferences(GuestExperiment& e, NetworkSource& net, const std::vector<RefCheck>& checks, const std::string& at);
// Step 3: only when the network changed (or the user accepted an indistinct one).
std::string recordGuestTest(GuestExperiment& e, NetworkSource& net, bool acceptIndistinct, const ProbeFn& probe, int timeoutMs,
                            const std::string& at, const CancelToken* cancel = nullptr);
// After the test, back on the main network.
std::string recordConfirmation(GuestExperiment& e, NetworkSource& net, const ProbeFn& probe, int timeoutMs, const std::string& at,
                               const CancelToken* cancel = nullptr);

}  // namespace faina::app
