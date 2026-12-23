// SPDX-License-Identifier: GPL-3.0-or-later
// Trust ledger (#30): every kind of identity change, with certificates generated while
// the test runs; load balancing without repeated alarms; storage; a real check against
// a TLS server on 127.0.0.1 that rotates its certificate.
#include <gtest/gtest.h>

#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <regex>
#include <sstream>
#include <thread>

#include "faina/app/job.hpp"
#include "faina/app/scan_session.hpp"
#include "faina/report.hpp"
#include "faina/app/trust_ledger.hpp"
#include "test_certs.hpp"

namespace fs = std::filesystem;
using namespace faina;
using namespace faina::app;
using faina::test::CertFactory;
using faina::test::FakeTcpServer;
using faina::test::FakeTlsServer;

namespace {

const std::string kRoot = FAINA_SOURCE_DIR;
const char* kCa1 = "CN=Home CA One,O=Faina tests";
const char* kCa2 = "CN=Other CA,O=Faina tests";
const char* kHost = "CN=router.home.arpa,O=Faina tests";

CertInfo leaf(const std::string& pem) {
  auto chain = parseCertificateChain(pem);
  EXPECT_FALSE(chain.empty());
  return chain.empty() ? CertInfo{} : chain.front();
}

struct Fixture {
  CertFactory f;
  CertFactory::Key ca1 = f.key(), ca2 = f.key(), k1 = f.key(), k2 = f.key(), k3 = f.key();
  std::string original = f.cert(kHost, k1, kCa1, ca1, 1, "20250101000000", "20270101000000");
};

TrustEntry followed(const CertInfo& first) {
  TrustEntry e;
  e.address = *Ipv4::parse("192.0.2.1");
  Observation o = observe(e, first, "2026-01-01T00:00:00Z");
  EXPECT_TRUE(o.firstUse);
  EXPECT_FALSE(o.alarm);
  return e;
}

struct TempDir {
  std::string path;
  TempDir() {
    path = (fs::temp_directory_path() / ("faina-trust-" + std::to_string(::getpid()) + "-" +
                                         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
               .string();
    fs::create_directories(path);
  }
  ~TempDir() { fs::remove_all(path); }
};

}  // namespace

TEST(TrustLedger, FingerprintsOfCertificateAndKey) {
  Fixture x;
  CertInfo a = leaf(x.original);
  EXPECT_EQ(a.sha256.size(), 64u);
  EXPECT_EQ(a.spkiSha256.size(), 64u);
  // The same key in another certificate has the same key fingerprint.
  CertInfo b = leaf(x.f.cert(kHost, x.k1, kCa1, x.ca1, 2));
  EXPECT_NE(a.sha256, b.sha256);
  EXPECT_EQ(a.spkiSha256, b.spkiSha256);
}

TEST(TrustLedger, SameCertificateIsNoChange) {
  Fixture x;
  TrustEntry e = followed(leaf(x.original));
  Observation o = observe(e, leaf(x.original), "2026-02-01T00:00:00Z");
  EXPECT_EQ(o.change, IdentityChange::None);
  EXPECT_FALSE(o.alarm);
  EXPECT_EQ(e.known[0].lastSeen, "2026-02-01T00:00:00Z");
  EXPECT_EQ(e.state, TrustState::Trusted);
}

TEST(TrustLedger, RenewedWithTheSameKey) {
  Fixture x;
  TrustEntry e = followed(leaf(x.original));
  Observation o = observe(e, leaf(x.f.cert(kHost, x.k1, kCa1, x.ca1, 2, "20260101000000", "20280101000000")), "t");
  EXPECT_EQ(o.change, IdentityChange::Renewed);
  EXPECT_TRUE(o.alarm);
  EXPECT_STREQ(identityChangeTone(o.change), "ok");  // a renewal is normal
  auto diff = identityDifferences(e.known[0], *e.pending);
  std::set<std::string> fields;
  for (const auto& d : diff) fields.insert(paramValue(d, "field"));
  EXPECT_TRUE(fields.count("not_after"));
  EXPECT_TRUE(fields.count("certificate"));
  EXPECT_FALSE(fields.count("key"));
  EXPECT_FALSE(fields.count("issuer"));
}

TEST(TrustLedger, NewKeySameIssuer) {
  Fixture x;
  TrustEntry e = followed(leaf(x.original));
  Observation o = observe(e, leaf(x.f.cert(kHost, x.k2, kCa1, x.ca1, 3)), "t");
  EXPECT_EQ(o.change, IdentityChange::NewKey);
  std::set<std::string> fields;
  for (const auto& d : identityDifferences(e.known[0], *e.pending)) fields.insert(paramValue(d, "field"));
  EXPECT_TRUE(fields.count("key"));
  EXPECT_FALSE(fields.count("issuer"));
}

TEST(TrustLedger, NewIssuer) {
  Fixture x;
  TrustEntry e = followed(leaf(x.original));
  Observation o = observe(e, leaf(x.f.cert(kHost, x.k2, kCa2, x.ca2, 4)), "t");
  EXPECT_EQ(o.change, IdentityChange::NewIssuer);
  EXPECT_STREQ(identityChangeTone(o.change), "warning");
}

TEST(TrustLedger, NowSelfSigned) {
  Fixture x;
  TrustEntry e = followed(leaf(x.original));
  Observation o = observe(e, leaf(x.f.cert(kHost, x.k3, kHost, x.k3, 5)), "t");
  EXPECT_EQ(o.change, IdentityChange::NowSelfSigned);
  // Even with the same key, a certificate that now signs itself is reported as such.
  TrustEntry e2 = followed(leaf(x.original));
  EXPECT_EQ(observe(e2, leaf(x.f.cert(kHost, x.k1, kHost, x.k1, 6)), "t").change, IdentityChange::NowSelfSigned);
}

TEST(TrustLedger, LoadBalancedCertificatesAlarmOnce) {
  Fixture x;
  std::string other = x.f.cert(kHost, x.k2, kCa1, x.ca1, 7);  // the second server behind the name
  TrustEntry e = followed(leaf(x.original));
  int alarms = 0;
  for (int round = 0; round < 5; ++round) {
    alarms += observe(e, leaf(other), "t").alarm;
    alarms += observe(e, leaf(x.original), "t").alarm;
  }
  EXPECT_EQ(alarms, 1);  // reported once, while the user has not decided
  EXPECT_EQ(e.state, TrustState::Changed);
  acceptPending(e);
  EXPECT_EQ(e.known.size(), 2u);
  for (int round = 0; round < 5; ++round) {
    EXPECT_FALSE(observe(e, leaf(other), "t").alarm);
    EXPECT_FALSE(observe(e, leaf(x.original), "t").alarm);
  }
  EXPECT_EQ(e.state, TrustState::Trusted);
}

TEST(TrustLedger, MarkForCheckKeepsTheChangeVisible) {
  Fixture x;
  TrustEntry e = followed(leaf(x.original));
  observe(e, leaf(x.f.cert(kHost, x.k2, kCa2, x.ca2, 8)), "t");
  markForCheck(e);
  EXPECT_EQ(e.state, TrustState::ToCheck);
  // A further new identity is still reported, and the state stays "to check".
  EXPECT_TRUE(observe(e, leaf(x.f.cert(kHost, x.k3, kCa2, x.ca2, 9)), "t").alarm);
  EXPECT_EQ(e.state, TrustState::ToCheck);
  acceptPending(e);
  EXPECT_EQ(e.state, TrustState::Trusted);
  EXPECT_FALSE(e.pending);
}

TEST(TrustLedger, KnownIdentitiesAreCapped) {
  Fixture x;
  TrustEntry e = followed(leaf(x.original));
  for (int i = 0; i < 12; ++i) {
    auto k = x.f.key();
    observe(e, leaf(x.f.cert(kHost, k, kCa1, x.ca1, 100 + i)), "2026-03-" + std::to_string(10 + i));
    acceptPending(e);
  }
  EXPECT_EQ(e.known.size(), kMaxIdentitiesPerEntry);
}

TEST(TrustLedger, StorageRoundTripAndNewerFileLeftAlone) {
  Fixture x;
  TempDir d;
  TrustLedger l;
  TrustEntry* e = l.follow(*Ipv4::parse("192.0.2.1"), 8443, "router.home.arpa");
  ASSERT_TRUE(e);
  EXPECT_EQ(l.follow(*Ipv4::parse("192.0.2.1"), 8443, "router.home.arpa"), e);  // no duplicates
  observe(*e, leaf(x.original), "2026-01-01T00:00:00Z");
  observe(*e, leaf(x.f.cert(kHost, x.k2, kCa2, x.ca2, 10)), "2026-02-01T00:00:00Z");
  ASSERT_TRUE(saveLedger(d.path, l));
  LoadedLedger back = loadLedger(d.path);
  ASSERT_EQ(back.ledger.entries.size(), 1u);
  const TrustEntry& b = back.ledger.entries[0];
  EXPECT_EQ(b.key(), "192.0.2.1:8443 router.home.arpa");
  EXPECT_EQ(b.known.size(), 1u);
  ASSERT_TRUE(b.pending);
  EXPECT_EQ(b.change, IdentityChange::NewIssuer);
  EXPECT_EQ(b.state, TrustState::Changed);

  auto j = nlohmann::json::parse(ledgerToJson(l));
  j["schema_version"] = 2;
  std::string newer = j.dump();
  std::ofstream(ledgerPath(d.path), std::ios::binary) << newer;
  std::ofstream(ledgerPath(d.path) + ".bak", std::ios::binary) << ledgerToJson(l);
  LoadedLedger n = loadLedger(d.path);
  EXPECT_TRUE(n.ledger.entries.empty());
  EXPECT_EQ(n.error.id, "error.trust_newer");
  std::ifstream in(ledgerPath(d.path), std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  EXPECT_EQ(ss.str(), newer);
  EXPECT_TRUE(deleteLedger(d.path));
}

TEST(TrustLedger, RejectsBrokenFiles) {
  EXPECT_EQ(ledgerFromJson("nope").error().id, "error.trust_json");
  EXPECT_EQ(ledgerFromJson("{\"schema\":\"faina.trust\",\"schema_version\":1,\"entries\":[{\"address\":\"1.2.3\"}]}").error().id,
            "error.trust_invalid");
  EXPECT_EQ(paramValue(ledgerFromJson("{\"schema\":\"faina.trust\",\"schema_version\":1,\"entries\":[{\"address\":\"192.0.2.1\","
                                      "\"port\":443,\"known\":[{\"sha256\":\"zz\"}]}]}")
                           .error()
                           .params,
                       "field"),
            "entries.known");
}

TEST(TrustLedger, CheckAgainstALoopbackServerThatRotates) {
  Fixture x;
  FakeTlsServer server(x.f, x.original, x.k1.pem());
  TrustEntry e;
  e.address = *Ipv4::parse("127.0.0.1");
  e.port = server.port();
  Observation o = checkEntry(posixPlatform(), e, "2026-01-01T00:00:00Z");
  ASSERT_TRUE(e.lastError.empty()) << e.lastError;
  EXPECT_TRUE(o.firstUse);
  EXPECT_FALSE(checkEntry(posixPlatform(), e, "t").alarm);
  server.setIdentity(x.f.cert(kHost, x.k1, kCa1, x.ca1, 11, "20260101000000", "20280101000000"), x.k1.pem());
  o = checkEntry(posixPlatform(), e, "t");
  EXPECT_EQ(o.change, IdentityChange::Renewed);
  EXPECT_TRUE(o.alarm);
  // Nothing answers: an error, not a change.
  TrustEntry gone;
  gone.address = e.address;
  gone.port = test::closedPort();
  o = checkEntry(posixPlatform(), gone, "t", 500, 500);
  EXPECT_FALSE(o.alarm);
  EXPECT_FALSE(gone.lastError.empty());
  EXPECT_TRUE(gone.known.empty());
}

TEST(TrustLedger, TextsNeverClaimAnAttackHappened) {
  // The change titles and summaries describe; only the list of possible causes may
  // mention interception, and never as the first cause.
  for (const char* loc : {"en-US", "it"}) {
    std::ifstream in(kRoot + "/resources/i18n/" + loc + "/trust.json");
    ASSERT_TRUE(in) << loc;
    auto j = nlohmann::json::parse(in);
    std::regex attack("attack|attacc|compromi|hijack|hacked|intercettat|intercepted", std::regex::icase);
    for (const char* change : {"renewed", "new_key", "new_issuer", "now_self_signed"}) {
      const auto& c = j["change"][change];
      for (const char* k : {"title", "summary"})
        EXPECT_FALSE(std::regex_search(c[k].get<std::string>(), attack)) << loc << " " << change << "." << k;
      ASSERT_TRUE(c["cause"].is_object()) << change;  // cause.1, cause.2, ... most ordinary first
      ASSERT_GE(c["cause"].size(), 2u);
      EXPECT_FALSE(std::regex_search(c["cause"]["1"].get<std::string>(), attack)) << loc << " " << change;
    }
  }
}

TEST(AppJob, RunsCancelsAndCountsGenerations) {
  app::Job j;
  std::atomic<int> steps{0};
  ASSERT_TRUE(j.start([&](app::Job& self) {
    for (int i = 0; i < 1000 && !self.cancelled(); ++i) {
      self.setProgress(static_cast<std::size_t>(i), 1000);
      ++steps;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  }));
  EXPECT_FALSE(j.start([](app::Job&) {}));  // one task at a time
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  j.cancel();
  j.wait();
  EXPECT_FALSE(j.running());
  EXPECT_LT(steps.load(), 1000);
  EXPECT_EQ(j.generation(), 1u);
  ASSERT_TRUE(j.start([](app::Job& self) { EXPECT_FALSE(self.cancelled()); }));  // a fresh token
  j.wait();
  EXPECT_EQ(j.generation(), 2u);
}

// ---- scan: the certificate of a TLS service, or why there is none (#93) ---------------------

namespace {
ScanConfig tlsScan(std::uint16_t port) {
  ScanConfig c;
  c.network = *Cidr::parse("127.0.0.1/32");
  c.ports = {port};
  c.pace = paceOptions(Pace::Normal, true);  // applet mode, as on the console test
  c.signaturesDir = kRoot + "/data/signatures";
  c.caBundlePath = kRoot + "/data/ca/cacert.pem";
  c.useIcmp = false;
  c.useMdns = c.useSsdp = false;
  c.networkCheckIntervalMs = 50;
  c.tlsRetryPauseMs = 100;
  return c;
}

const TlsTargetReport* onlyTls(const ScanSnapshot& snap) {
  if (snap.hosts.size() != 1 || snap.hosts[0].tls.size() != 1) return nullptr;
  return &snap.hosts[0].tls[0];
}
}  // namespace

TEST(ScanTls, CertificateOfALoopbackServer) {
  Fixture x;
  FakeTlsServer server(x.f, x.original, x.k1.pem());
  ScanSession s(posixPlatform(), [] { return true; });
  ASSERT_TRUE(s.start(tlsScan(server.port())));
  s.wait();
  auto snap = s.snapshot();
  const TlsTargetReport* t = onlyTls(snap);
  ASSERT_NE(t, nullptr);
  ASSERT_TRUE(t->certificate);
  EXPECT_TRUE(t->certificate->handshakeOk);
  ASSERT_EQ(t->certificate->chain.size(), 1u);
  EXPECT_EQ(t->certificate->chain[0].sha256, leaf(x.original).sha256);
  EXPECT_EQ(t->certificateAttempts, 1);
  EXPECT_TRUE(t->skipped.empty());
  EXPECT_FALSE(t->versions.empty());  // probed after the certificate
}

// A TLS service that refuses every handshake (an alert): the scan tries twice and keeps
// mbedTLS' reason, in the snapshot and in the exported report.
TEST(ScanTls, FailedCertificateKeepsTheReason) {
  FakeTcpServer alert([](int fd) {
    FakeTcpServer::readSome(fd, 3000, 5);
    FakeTcpServer::sendAll(fd, std::string("\x15\x03\x03\x00\x02\x02\x28", 7));  // fatal handshake_failure
  });
  ScanSession s(posixPlatform(), [] { return true; });
  ASSERT_TRUE(s.start(tlsScan(alert.port())));
  s.wait();
  auto snap = s.snapshot();
  ASSERT_EQ(snap.hosts.size(), 1u);
  ASSERT_FALSE(snap.hosts[0].services.empty());
  EXPECT_TRUE(snap.hosts[0].services[0].tls);  // an alert is a TLS answer
  const TlsTargetReport* t = onlyTls(snap);
  ASSERT_NE(t, nullptr);
  ASSERT_TRUE(t->certificate);
  EXPECT_FALSE(t->certificate->handshakeOk);
  EXPECT_EQ(t->certificate->error, "error.tls_handshake_failed");
  EXPECT_EQ(t->certificate->errorDetail.rfind("mbedtls -0x", 0), 0u) << t->certificate->errorDetail;
  EXPECT_NE(t->certificate->errorDetail.find(" step "), std::string::npos);
  EXPECT_EQ(t->certificateAttempts, 2);
  auto j = nlohmann::json::parse(exportJson(s.report()));
  ASSERT_EQ(j["tls"].size(), 1u);
  EXPECT_EQ(j["tls"][0]["certificate_attempts"], 2);
  EXPECT_EQ(j["tls"][0]["certificate"]["error_detail"], t->certificate->errorDetail);
}

// More web services than the scan checks: the TLS ones left out say so.
TEST(ScanTls, ServicesOverTheLimitAreListedAsSkipped) {
  Fixture x;
  FakeTlsServer server(x.f, x.original, x.k1.pem());
  ScanConfig c = tlsScan(server.port());
  c.maxWebTargets = 0;
  ScanSession s(posixPlatform(), [] { return true; });
  ASSERT_TRUE(s.start(c));
  s.wait();
  auto snap = s.snapshot();
  const TlsTargetReport* t = onlyTls(snap);
  ASSERT_NE(t, nullptr);
  EXPECT_EQ(t->skipped, "limit");
  EXPECT_FALSE(t->certificate);
  auto j = nlohmann::json::parse(exportJson(s.report()));
  EXPECT_EQ(j["tls"][0]["skipped"], "limit");
}
