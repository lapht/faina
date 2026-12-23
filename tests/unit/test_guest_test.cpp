// SPDX-License-Identifier: GPL-3.0-or-later
// Guest Wi-Fi isolation test (#26): every result path, with a simulated network change
// and probes that answer as told; one run against real loopback servers. No SSID exists
// anywhere in the experiment.
#include <gtest/gtest.h>

#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>

#include "fake_server.hpp"
#include "faina/app/guest_test.hpp"

namespace fs = std::filesystem;
using namespace faina;
using namespace faina::app;

namespace {

Ipv4 ip(const char* s) { return *Ipv4::parse(s); }

NetworkFingerprint net(const char* addr, const char* gw, std::vector<const char*> dns = {}, const char* mask = "255.255.255.0") {
  NetworkFingerprint f;
  f.address = ip(addr);
  f.netmask = ip(mask);
  f.gateway = ip(gw);
  for (const char* d : dns) f.dns.push_back(ip(d));
  return f;
}

// The network the "console" is on: tests move it, like the system settings would.
struct FakeNetwork : NetworkSource {
  std::optional<NetworkFingerprint> now;
  int calls = 0;
  std::function<void(int)> onCall;  // e.g. change network in the middle of a test
  std::optional<NetworkFingerprint> current() override {
    ++calls;
    if (onCall) onCall(calls);
    return now;
  }
};

// Probes answer from a table: address:port -> state.
struct FakeProbe {
  std::map<std::string, TcpState> table;
  ProbeFn fn() {
    return [this](Ipv4 a, std::uint16_t p, int, const CancelToken*) {
      TcpOutcome o;
      auto it = table.find(a.str() + ":" + std::to_string(p));
      o.state = it == table.end() ? TcpState::Timeout : it->second;
      return o;
    };
  }
};

const NetworkFingerprint kMain = net("192.168.1.30", "192.168.1.1", {"192.168.1.1"});
const NetworkFingerprint kGuest = net("192.168.50.12", "192.168.50.1", {"192.168.50.1"});

// An experiment with two references saved on the main network.
GuestExperiment prepared(FakeNetwork& n, FakeProbe& p) {
  GuestExperiment e;
  e.references = {{ip("192.168.1.1"), 80, "router_admin", "Router admin page"},
                  {ip("192.168.1.20"), 445, "scan_service", "smb"},
                  {ip("192.168.1.99"), 22, "manual", "manual"}};
  n.now = kMain;
  p.table = {{"192.168.1.1:80", TcpState::Open}, {"192.168.1.20:445", TcpState::Open}};
  auto checks = checkReferences(e.references, p.fn(), 500);
  EXPECT_EQ(saveReferences(e, n, checks, "t0"), "");
  EXPECT_EQ(e.references.size(), 2u);  // the one that did not answer is not kept
  EXPECT_EQ(e.phase, GuestPhase::WaitingGuest);
  return e;
}

struct TempDir {
  std::string path;
  TempDir() {
    path = (fs::temp_directory_path() / ("faina-guest-" + std::to_string(::getpid()) + "-" +
                                         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
               .string();
    fs::create_directories(path);
  }
  ~TempDir() { fs::remove_all(path); }
};

}  // namespace

TEST(GuestTest, NetworkChangeDetection) {
  EXPECT_EQ(compareNetworks(kMain, std::nullopt), NetworkChange::NoNetwork);
  EXPECT_EQ(compareNetworks(kMain, kMain), NetworkChange::Same);
  EXPECT_EQ(compareNetworks(kMain, net("192.168.1.77", "192.168.1.1", {"192.168.1.1"})), NetworkChange::Same);  // new address
  EXPECT_EQ(compareNetworks(kMain, kGuest), NetworkChange::Different);
  EXPECT_EQ(compareNetworks(kMain, net("192.168.1.30", "192.168.1.254", {"192.168.1.1"})), NetworkChange::Different);
  EXPECT_EQ(compareNetworks(kMain, net("192.168.1.31", "192.168.1.1", {"9.9.9.9"})), NetworkChange::Indistinct);
}

TEST(GuestTest, NeedsAnAnsweringReference) {
  FakeNetwork n;
  FakeProbe p;
  n.now = kMain;
  GuestExperiment e;
  e.references = {{ip("192.168.1.99"), 22, "manual", "manual"}};
  auto checks = checkReferences(e.references, p.fn(), 100);
  EXPECT_EQ(saveReferences(e, n, checks, "t"), "note.guest_no_reference");
  EXPECT_EQ(e.phase, GuestPhase::Choosing);
}

TEST(GuestTest, RefusesToTestFromTheSameNetworkOrWithoutOne) {
  FakeNetwork n;
  FakeProbe p;
  GuestExperiment e = prepared(n, p);
  n.now = net("192.168.1.31", "192.168.1.1", {"192.168.1.1"});  // only the address changed
  EXPECT_EQ(recordGuestTest(e, n, false, p.fn(), 100, "t"), "note.guest_still_main");
  n.now.reset();
  EXPECT_EQ(recordGuestTest(e, n, false, p.fn(), 100, "t"), "note.guest_no_network");
  n.now = net("192.168.1.31", "192.168.1.1", {"203.0.113.53"});
  EXPECT_EQ(recordGuestTest(e, n, false, p.fn(), 100, "t"), "note.guest_indistinct");
  EXPECT_EQ(e.phase, GuestPhase::WaitingGuest);
  EXPECT_EQ(e.verdict(), GuestVerdict::None);
}

TEST(GuestTest, ReachableMeansNotIsolated) {
  FakeNetwork n;
  FakeProbe p;
  GuestExperiment e = prepared(n, p);
  n.now = kGuest;
  p.table = {{"192.168.1.20:445", TcpState::Refused}};  // a refusal is an answer
  ASSERT_EQ(recordGuestTest(e, n, false, p.fn(), 100, "t1"), "");
  EXPECT_EQ(e.verdict(), GuestVerdict::NotIsolated);
  EXPECT_EQ(e.fromGuest[1].outcome, RefOutcome::Reachable);
  EXPECT_EQ(e.fromGuest[0].outcome, RefOutcome::NotReachable);
}

TEST(GuestTest, NotReachableThenConfirmedFromTheMainNetwork) {
  FakeNetwork n;
  FakeProbe p;
  GuestExperiment e = prepared(n, p);
  n.now = kGuest;
  p.table.clear();
  ASSERT_EQ(recordGuestTest(e, n, false, p.fn(), 100, "t1"), "");
  EXPECT_EQ(e.verdict(), GuestVerdict::NotReachable);
  bool suggested = false;
  for (const auto& r : e.reasons()) suggested |= r.id == "note.guest_confirm_suggested";
  EXPECT_TRUE(suggested);
  // Confirmation needs the main network back.
  EXPECT_EQ(recordConfirmation(e, n, p.fn(), 100, "t2"), "note.guest_not_main");
  n.now = net("192.168.1.44", "192.168.1.1", {"192.168.1.1"});  // back, with a new address
  p.table = {{"192.168.1.1:80", TcpState::Open}, {"192.168.1.20:445", TcpState::Open}};
  ASSERT_EQ(recordConfirmation(e, n, p.fn(), 100, "t2"), "");
  EXPECT_EQ(e.phase, GuestPhase::Confirmed);
  EXPECT_EQ(e.verdict(), GuestVerdict::NotReachable);
}

TEST(GuestTest, ReferenceThatWentOfflineMakesItInconclusive) {
  FakeNetwork n;
  FakeProbe p;
  GuestExperiment e = prepared(n, p);
  n.now = kGuest;
  p.table.clear();
  ASSERT_EQ(recordGuestTest(e, n, false, p.fn(), 100, "t1"), "");
  n.now = kMain;
  p.table = {{"192.168.1.1:80", TcpState::Open}};  // the NAS went to sleep
  ASSERT_EQ(recordConfirmation(e, n, p.fn(), 100, "t2"), "");
  EXPECT_EQ(e.verdict(), GuestVerdict::Inconclusive);
  bool offline = false;
  for (const auto& r : e.reasons()) offline |= r.id == "note.guest_reference_offline" && paramValue(r.params, "reference") == "smb";
  EXPECT_TRUE(offline);
}

TEST(GuestTest, IndistinctNetworkIsInconclusiveEvenIfSomethingAnswers) {
  FakeNetwork n;
  FakeProbe p;
  GuestExperiment e = prepared(n, p);
  n.now = net("192.168.1.31", "192.168.1.1", {"203.0.113.53"});
  ASSERT_EQ(recordGuestTest(e, n, /*acceptIndistinct=*/true, p.fn(), 100, "t1"), "");
  EXPECT_EQ(e.verdict(), GuestVerdict::Inconclusive);  // it may still be the main network
}

TEST(GuestTest, ErrorsAndCancelAreNotResults) {
  FakeNetwork n;
  FakeProbe p;
  GuestExperiment e = prepared(n, p);
  n.now = kGuest;
  p.table = {{"192.168.1.1:80", TcpState::Error}};
  ASSERT_EQ(recordGuestTest(e, n, false, p.fn(), 100, "t1"), "");
  EXPECT_EQ(e.verdict(), GuestVerdict::Inconclusive);
  GuestExperiment e2 = prepared(n, p);
  n.now = kGuest;
  CancelToken c;
  c.cancel();
  EXPECT_EQ(recordGuestTest(e2, n, false, p.fn(), 100, "t1", &c), "note.cancelled");
  EXPECT_EQ(e2.phase, GuestPhase::WaitingGuest);
}

TEST(GuestTest, NetworkThatMovesDuringTheChecksIsNotTrusted) {
  FakeNetwork n;
  FakeProbe p;
  GuestExperiment e = prepared(n, p);
  n.now = kGuest;
  n.calls = 0;
  n.onCall = [&](int call) {
    if (call == 2) n.now = kMain;  // roamed back (or slept and woke elsewhere) while checking
  };
  EXPECT_EQ(recordGuestTest(e, n, false, p.fn(), 100, "t1"), "note.guest_network_moved");
  EXPECT_EQ(e.phase, GuestPhase::WaitingGuest);
}

TEST(GuestTest, SurvivesClosingTheAppAndStoresNoSsid) {
  TempDir d;
  FakeNetwork n;
  FakeProbe p;
  GuestExperiment e = prepared(n, p);
  ASSERT_TRUE(saveGuest(d.path, e));
  // "Closing the app": everything comes back from the file.
  LoadedGuest l = loadGuest(d.path);
  ASSERT_TRUE(l.experiment);
  EXPECT_EQ(l.experiment->phase, GuestPhase::WaitingGuest);
  EXPECT_EQ(l.experiment->references.size(), 2u);
  EXPECT_EQ(l.experiment->main.gateway, kMain.gateway);
  // Continue after reopening: test from the guest network, save again, reload.
  n.now = kGuest;
  p.table = {{"192.168.1.1:80", TcpState::Open}};
  ASSERT_EQ(recordGuestTest(*l.experiment, n, false, p.fn(), 100, "t1"), "");
  ASSERT_TRUE(saveGuest(d.path, *l.experiment));
  LoadedGuest again = loadGuest(d.path);
  ASSERT_TRUE(again.experiment);
  EXPECT_EQ(again.experiment->verdict(), GuestVerdict::NotIsolated);
  std::ifstream in(guestPath(d.path));
  std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  for (const char* k : {"ssid", "SSID", "wifi", "network_name"}) EXPECT_EQ(text.find(k), std::string::npos) << k;
  // Broken and newer files are reported and left alone.
  std::ofstream(guestPath(d.path)) << "{\"schema\":\"faina.guest_test\",\"schema_version\":9}";
  fs::remove(guestPath(d.path) + ".bak");
  LoadedGuest newer = loadGuest(d.path);
  EXPECT_FALSE(newer.experiment);
  EXPECT_EQ(newer.error.id, "error.guest_newer");
  EXPECT_TRUE(deleteGuest(d.path));
  EXPECT_FALSE(loadGuest(d.path).experiment);
  EXPECT_TRUE(loadGuest(d.path).error.id.empty());  // nothing saved is not an error
}

TEST(GuestTest, RealProbesAgainstLoopback) {
  test::FakeTcpServer open([](int) {});
  GuestExperiment e;
  e.references = {{ip("127.0.0.1"), open.port(), "manual", "open"}, {ip("127.0.0.1"), test::closedPort(), "manual", "closed"}};
  auto checks = checkReferences(e.references, tcpProbe(posixPlatform()), 1000);
  ASSERT_EQ(checks.size(), 2u);
  EXPECT_EQ(checks[0].outcome, RefOutcome::Reachable);
  EXPECT_EQ(checks[1].outcome, RefOutcome::Reachable);  // refused: the host answered
  EXPECT_EQ(checks[1].state, "closed");
}
