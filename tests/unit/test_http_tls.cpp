// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <fstream>
#include <nlohmann/json.hpp>

#include "fake_server.hpp"
#include "faina/findings.hpp"
#include "faina/http.hpp"
#include "faina/report.hpp"
#include "faina/tls.hpp"

using namespace faina;
using test::FakeTcpServer;

namespace {
const Ipv4 kLoop{0x7F000001u};
bool has(const std::vector<Finding>& f, const std::string& id) {
  for (auto& x : f)
    if (x.id == id) return true;
  return false;
}
}  // namespace

TEST(HttpAnalysis, PlainHttpWithoutRedirect) {
  auto head = parseHttpHead("HTTP/1.1 200 OK\r\nServer: Apache/2.4.41 (Ubuntu)\r\nX-Powered-By: PHP/7.4.3\r\n\r\n");
  HttpTarget t{kLoop, 80, false, "", "/"};
  auto f = analyzeHttpHead(*head, t);
  EXPECT_TRUE(has(f, "http_no_https_redirect"));
  EXPECT_TRUE(has(f, "http_csp_missing"));
  EXPECT_TRUE(has(f, "http_nosniff_missing"));
  EXPECT_TRUE(has(f, "http_clickjacking_unprotected"));
  EXPECT_TRUE(has(f, "http_server_version"));
  EXPECT_TRUE(has(f, "http_powered_by"));
  EXPECT_FALSE(has(f, "http_hsts_missing"));
}

TEST(HttpAnalysis, RedirectToHttpsIsFine) {
  auto head = parseHttpHead("HTTP/1.1 301 Moved\r\nLocation: https://example.test/\r\nServer: nginx\r\n\r\n");
  auto f = analyzeHttpHead(*head, HttpTarget{kLoop, 80, false, "", "/"});
  EXPECT_FALSE(has(f, "http_no_https_redirect"));
  EXPECT_FALSE(has(f, "http_csp_missing"));  // not judged on a redirect
  EXPECT_FALSE(has(f, "http_server_version"));
}

TEST(HttpAnalysis, HardenedHttps) {
  auto head = parseHttpHead(
      "HTTP/1.1 200 OK\r\nStrict-Transport-Security: max-age=31536000\r\nContent-Security-Policy: default-src 'self'; "
      "frame-ancestors 'none'\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n"
      "Set-Cookie: sid=abc; Secure; HttpOnly\r\nSet-Cookie: theme=dark\r\n\r\n");
  auto f = analyzeHttpHead(*head, HttpTarget{kLoop, 443, true, "", "/"});
  EXPECT_FALSE(has(f, "http_hsts_missing"));
  EXPECT_FALSE(has(f, "http_clickjacking_unprotected"));
  ASSERT_TRUE(has(f, "http_cookie_insecure"));
  for (auto& x : f)
    if (x.id == "http_cookie_insecure") EXPECT_EQ(paramValue(x.params, "cookie"), "theme");
}

TEST(HttpCheck, AgainstLoopbackServer) {
  FakeTcpServer srv([](int fd) {
    std::string req = FakeTcpServer::readSome(fd, 2000, 20);
    if (req.find("Host: 127.0.0.1:") == std::string::npos) return;
    FakeTcpServer::sendAll(fd, "HTTP/1.1 200 OK\r\nServer: nginx/1.18.0\r\nX-Evil: \x1b[2J\r\n\r\n");
  });
  auto rep = checkHttp(posixPlatform(), HttpTarget{kLoop, srv.port(), false, "", "/"});
  ASSERT_TRUE(rep.ok) << rep.error;
  EXPECT_EQ(rep.status, 200);
  bool sanitized = false;
  for (auto& h : rep.headers)
    if (h.name == "X-Evil") sanitized = h.value == "\\x1b[2J";
  EXPECT_TRUE(sanitized);
  auto closed = checkHttp(posixPlatform(), HttpTarget{kLoop, test::closedPort(), false, "", "/"});
  EXPECT_FALSE(closed.ok);
  EXPECT_EQ(closed.error, "error.connection_refused");
}

TEST(TlsVersions, DetectsLegacyOnlyServer) {
  // A fake "TLS 1.0 only" server: ServerHello 1.0 to a 1.0 hello, alert otherwise.
  FakeTcpServer srv([](int fd) {
    std::string ch = FakeTcpServer::readSome(fd, 2000, 11);
    if (ch.size() < 11) return;
    int legacy = (static_cast<unsigned char>(ch[9]) << 8) | static_cast<unsigned char>(ch[10]);
    bool offers13 = ch.find(std::string("\x00\x2b", 2)) != std::string::npos;
    if (legacy == 0x0301 && !offers13) {
      std::string body = std::string("\x03\x01", 2) + std::string(32, '\x22') + std::string("\x00\x00\x2f\x00", 4);
      std::string hs = std::string("\x02\x00\x00", 3) + static_cast<char>(body.size()) + body;
      FakeTcpServer::sendAll(fd, std::string("\x16\x03\x01\x00", 4) + static_cast<char>(hs.size()) + hs);
    } else {
      FakeTcpServer::sendAll(fd, std::string("\x15\x03\x01\x00\x02\x02\x46", 7));
    }
  });
  auto v = probeTlsVersions(posixPlatform(), kLoop, srv.port(), "", TlsProbeOptions{});
  ASSERT_EQ(v.size(), 5u);
  for (auto& r : v) {
    if (r.version == kTls10) {
      EXPECT_EQ(r.support, VersionSupport::Accepted);
      EXPECT_EQ(r.cipherSuite, 0x002F);
    } else {
      EXPECT_EQ(r.support, VersionSupport::Rejected) << tlsVersionId(r.version);
      EXPECT_EQ(r.alert, 70);
    }
  }
  auto f = versionFindings(v, "x");
  EXPECT_TRUE(has(f, "tls_legacy_accepted"));
  EXPECT_TRUE(has(f, "tls_no_tls13"));
}

TEST(Certificates, HostNameMatching) {
  CertInfo c;
  c.dnsNames = {"*.home.arpa", "nas.example.test"};
  c.ipAddresses = {"192.0.2.10"};
  EXPECT_TRUE(certificateMatchesHost(c, "printer.home.arpa"));
  EXPECT_TRUE(certificateMatchesHost(c, "NAS.example.test."));
  EXPECT_FALSE(certificateMatchesHost(c, "a.b.home.arpa"));
  EXPECT_FALSE(certificateMatchesHost(c, "home.arpa"));
  EXPECT_TRUE(certificateMatchesHost(c, "192.0.2.10"));
  EXPECT_FALSE(certificateMatchesHost(c, "192.0.2.11"));
  CertInfo cn;
  cn.commonName = "legacy.example.test";
  EXPECT_TRUE(certificateMatchesHost(cn, "legacy.example.test"));
  CertInfo bad;
  bad.dnsNames = {"*.com"};
  EXPECT_FALSE(certificateMatchesHost(bad, "example.com"));
}

TEST(Certificates, ClockPlausibilityGuardsExpiry) {
  CertReport r;
  r.handshakeOk = true;
  CertInfo leaf;
  leaf.dnsNames = {"localhost"};
  leaf.notBeforeUnix = 1577836800;  // 2020-01-01
  leaf.notAfterUnix = 1609459200;   // 2021-01-01
  leaf.notAfter = "2021-01-01T00:00:00Z";
  r.chain = {leaf};
  r.trust = ChainTrust::Trusted;

  evaluateCertificate(r, "localhost", buildEpoch() + 86400, 30);
  EXPECT_TRUE(r.clockPlausible);
  auto f = certificateFindings(r, "t");
  EXPECT_TRUE(has(f, "tls_cert_expired"));
  EXPECT_FALSE(has(f, "clock_unreliable"));

  // A console that thinks it is 2015: never call the certificate expired.
  evaluateCertificate(r, "localhost", 1420070400, 30);
  EXPECT_FALSE(r.clockPlausible);
  EXPECT_FALSE(r.daysLeft);
  f = certificateFindings(r, "t");
  EXPECT_TRUE(has(f, "clock_unreliable"));
  EXPECT_FALSE(has(f, "tls_cert_expired"));
  EXPECT_FALSE(has(f, "tls_cert_not_yet_valid"));
  // Absurdly far in the future is not plausible either.
  EXPECT_FALSE(isClockPlausible(buildEpoch() + 50LL * 365 * 86400));
}

TEST(Certificates, MozillaBundleParsesCompletely) {
  // The list shipped in the .nro romfs must be fully readable by the linked mbedTLS.
  auto meta = nlohmann::json::parse(std::ifstream(std::string(FAINA_SOURCE_DIR) + "/data/ca/cacert.json"));
  CaBundleInfo info = inspectCaBundle(std::string(FAINA_SOURCE_DIR) + "/data/ca/cacert.pem");
  EXPECT_TRUE(info.readable);
  EXPECT_EQ(info.failed, 0u);
  EXPECT_EQ(info.certificates, meta["certificates"].get<std::size_t>());
  EXPECT_FALSE(inspectCaBundle("/nonexistent/cacert.pem").readable);
}

TEST(Certificates, SelfSignedAtHomeIsNotABrokenChain) {
  CertReport r;
  r.handshakeOk = true;
  CertInfo leaf;
  leaf.dnsNames = {"router.home.arpa"};
  leaf.subject = "CN=router.home.arpa";
  leaf.selfIssued = true;
  leaf.notBeforeUnix = buildEpoch() - 86400;
  leaf.notAfterUnix = buildEpoch() + 400LL * 86400;
  r.chain = {leaf};
  r.trust = ChainTrust::Untrusted;
  r.verifyIssues = {"not_trusted"};
  evaluateCertificate(r, "router.home.arpa", buildEpoch() + 86400, 30);

  r.localTarget = true;  // 192.168.x.x, 10.x, 172.16/12, link-local, loopback
  auto f = certificateFindings(r, "t");
  EXPECT_TRUE(has(f, "tls_cert_self_signed_local"));
  EXPECT_FALSE(has(f, "tls_cert_self_signed"));
  EXPECT_FALSE(has(f, "tls_chain_untrusted"));

  // Another problem in the chain is still reported.
  r.verifyIssues = {"not_trusted", "bad_key"};
  EXPECT_TRUE(has(certificateFindings(r, "t"), "tls_chain_untrusted"));

  r.verifyIssues = {"not_trusted"};
  r.localTarget = false;  // a public server
  f = certificateFindings(r, "t");
  EXPECT_TRUE(has(f, "tls_cert_self_signed"));
  EXPECT_FALSE(has(f, "tls_cert_self_signed_local"));
  EXPECT_TRUE(has(f, "tls_chain_untrusted"));
}

TEST(Findings, SeverityTonesFollowTheBrand) {
  EXPECT_STREQ(severityTone(Severity::High), "risk");
  EXPECT_STREQ(severityTone(Severity::Medium), "warning");
  EXPECT_STREQ(severityTone(Severity::Low), "warning");
  EXPECT_STREQ(severityTone(Severity::Info), "info");
  // Every tone is a severity defined in brand/tokens.json.
  auto tokens = nlohmann::json::parse(std::ifstream(std::string(FAINA_SOURCE_DIR) + "/brand/tokens.json"));
  for (Severity s : {Severity::Info, Severity::Low, Severity::Medium, Severity::High})
    EXPECT_TRUE(tokens["severity"].contains(severityTone(s))) << severityTone(s);
}

TEST(Report, JsonIsVersionedAndStable) {
  Report r;
  r.meta.command = "scan";
  r.meta.target = "127.0.0.1/32";
  r.meta.platform = "test";
  r.meta.startedAt = buildEpoch();
  r.ports.push_back({kLoop, 22, TcpState::Open, 1});
  r.portsProbed = 3;
  ServiceInfo s;
  s.address = kLoop;
  s.port = 22;
  s.service = "ssh";
  s.confidence = Confidence::High;
  s.evidence.push_back({"banner", "SSH-2.0-x"});
  r.services.push_back(s);
  r.findings.push_back(makeFinding("telnet_open", {{"port", "23"}}, "127.0.0.1:23"));
  auto j = nlohmann::json::parse(exportJson(r));
  EXPECT_EQ(j["schema"], "faina.report");
  EXPECT_EQ(j["schema_version"], 1);
  EXPECT_EQ(j["ports"]["probed"], 3);
  EXPECT_EQ(j["services"][0]["confidence"], "high");
  EXPECT_EQ(j["findings"][0]["id"], "telnet_open");
  EXPECT_EQ(j["findings"][0]["severity"], "high");
  EXPECT_EQ(j["findings"][0]["params"]["port"], "23");
  EXPECT_EQ(j["findings"][0]["lesson"], "cleartext-protocols");
  r.meta.clockPlausible = false;
  EXPECT_TRUE(nlohmann::json::parse(exportJson(r))["started_at"].is_null());
}
