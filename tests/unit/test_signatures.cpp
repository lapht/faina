// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "faina/signatures.hpp"

using namespace faina;

TEST(LinePattern, LiteralsCapturesAndWildcards) {
  Params caps;
  EXPECT_TRUE(matchLinePattern("SSH-2.0-OpenSSH_{version}", "SSH-2.0-OpenSSH_9.6p1 Ubuntu-3ubuntu13", false, &caps));
  ASSERT_EQ(caps.size(), 1u);
  EXPECT_EQ(caps[0].second, "9.6p1");
  EXPECT_TRUE(matchLinePattern("SSH-{protocol}-{software}", "SSH-2.0-dropbear_2022.83", false, &caps));
  EXPECT_EQ(paramValue(caps, "protocol"), "2.0");
  EXPECT_EQ(paramValue(caps, "software"), "dropbear_2022.83");
  EXPECT_TRUE(matchLinePattern("220*FTP", "220 Welcome to the FTP service", false, nullptr));
  EXPECT_FALSE(matchLinePattern("220*FTP", "220 mail ESMTP", false, nullptr));
  EXPECT_TRUE(matchLinePattern("server: nginx/{version}", "Server: nginx/1.25.3", true, &caps));
  EXPECT_EQ(caps[0].second, "1.25.3");
  EXPECT_FALSE(matchLinePattern("server: nginx/{version}", "Server: nginx/1.25.3", false, nullptr));
  EXPECT_FALSE(matchLinePattern("SSH-2.0-OpenSSH_{version}", "SSH-2.0-OpenSSH_", false, nullptr));
  EXPECT_TRUE(matchLinePattern("\\* OK", "* OK ready", false, nullptr));
  // Anchored at the start.
  EXPECT_FALSE(matchLinePattern("OK", "* OK", false, nullptr));
}

TEST(LinePattern, Validation) {
  EXPECT_EQ(validateLinePattern("SSH-{version}"), "");
  EXPECT_NE(validateLinePattern(""), "");
  EXPECT_NE(validateLinePattern("{version}"), "");
  EXPECT_NE(validateLinePattern("a{x}{y}"), "");
  EXPECT_NE(validateLinePattern("a*{y}"), "");
  EXPECT_NE(validateLinePattern("a{Bad}"), "");
  EXPECT_NE(validateLinePattern("a{open"), "");
}

TEST(SignatureDb, RejectsInvalidFiles) {
  auto bad = [](const std::string& json) { return SignatureDb::loadFromStrings({{"t.json", json}}); };
  EXPECT_FALSE(bad("not json"));
  EXPECT_FALSE(bad(R"({"schema_version": 2})"));
  EXPECT_FALSE(bad(R"({"schema_version": 1, "extra": 1})"));
  EXPECT_FALSE(bad(R"({"schema_version": 1, "signatures": [{"id": "x", "service": "ssh", "probe": "banner",
                     "confidence": "high", "match": {"line": "SSH-"}}]})"))
      << "source is mandatory";
  EXPECT_FALSE(bad(R"({"schema_version": 1, "signatures": [{"id": "x", "service": "SSH", "probe": "banner",
                     "confidence": "high", "match": {"line": "SSH-"}, "source": "RFC 4253"}]})"));
  EXPECT_FALSE(bad(R"({"schema_version": 1, "signatures": [{"id": "x", "service": "ssh", "probe": "udp",
                     "confidence": "high", "match": {"line": "SSH-"}, "source": "RFC 4253"}]})"));
  EXPECT_FALSE(bad(R"({"schema_version": 1, "signatures": [{"id": "x", "service": "ssh", "probe": "banner",
                     "confidence": "high", "match": {"regex": ".*"}, "source": "RFC 4253"}]})"));
  auto dup = SignatureDb::loadFromStrings(
      {{"a.json", R"({"schema_version": 1, "signatures": [{"id": "x", "service": "ssh", "probe": "banner", "confidence": "high", "match": {"line": "SSH-"}, "source": "RFC 4253"}]})"},
       {"b.json", R"({"schema_version": 1, "signatures": [{"id": "x", "service": "ssh", "probe": "banner", "confidence": "high", "match": {"line": "SSH-"}, "source": "RFC 4253"}]})"}});
  EXPECT_FALSE(dup);
}

class RepoSignatures : public ::testing::Test {
 protected:
  static void SetUpTestSuite() {
    auto r = SignatureDb::loadDirectory(std::string(FAINA_SOURCE_DIR) + "/data/signatures");
    ASSERT_TRUE(r) << paramValue(r.error().params, "detail");
    db_ = new SignatureDb(std::move(r).value());
  }
  static void TearDownTestSuite() { delete db_; }
  static SignatureDb* db_;

  void expect(Probe p, const std::string& data, const std::string& service, const std::string& version = "") {
    auto m = db_->match(p, data);
    ASSERT_TRUE(m) << data;
    EXPECT_EQ(m->signature->service, service) << data;
    EXPECT_EQ(m->version, version) << data;
  }
};
SignatureDb* RepoSignatures::db_ = nullptr;

TEST_F(RepoSignatures, BannersFromTestServers) {
  expect(Probe::Banner, "SSH-2.0-OpenSSH_9.6p1 Ubuntu-3ubuntu13\r\n", "ssh", "9.6p1");
  expect(Probe::Banner, "SSH-2.0-dropbear_2022.83\r\n", "ssh", "2022.83");
  expect(Probe::Banner, "SSH-2.0-Go\r\n", "ssh");
  expect(Probe::Banner, "220 (vsFTPd 3.0.5)\r\n", "ftp", "3.0.5");
  expect(Probe::Banner, "220 ProFTPD Server (Debian) [::ffff:192.0.2.1]\r\n", "ftp");
  expect(Probe::Banner, "220 mail.example.test ESMTP Postfix (Ubuntu)\r\n", "smtp");
  expect(Probe::Banner, "220 mx.example.test ESMTP Exim 4.97 Mon, 01 Jan 2026 00:00:00 +0000\r\n", "smtp", "4.97");
  expect(Probe::Banner, "+OK Dovecot (Ubuntu) ready.\r\n", "pop3");
  expect(Probe::Banner, "* OK [CAPABILITY IMAP4rev1 SASL-IR] Dovecot (Ubuntu) ready.\r\n", "imap");
  expect(Probe::Banner, std::string("\xff\xfd\x18\xff\xfd\x20", 6), "telnet");
  expect(Probe::Banner, "RFB 003.008\n", "vnc", "003.008");
  std::string mysql = std::string("\x4a\x00\x00\x00\x0a", 5) + "8.0.36-0ubuntu0.22.04.1" + std::string("\x00", 1) + "rest";
  expect(Probe::Banner, mysql, "mysql", "8.0.36-0ubuntu0.22.04.1");
  EXPECT_FALSE(db_->match(Probe::Banner, "random garbage\r\n"));
}

TEST_F(RepoSignatures, HttpReplies) {
  expect(Probe::Http, "HTTP/1.1 200 OK\r\nServer: nginx/1.24.0 (Ubuntu)\r\n\r\n", "http", "1.24.0");
  expect(Probe::Http, "HTTP/1.1 200 OK\r\nServer: nginx\r\n\r\n", "http");
  expect(Probe::Http, "HTTP/1.1 404 Not Found\r\nApi-Version: 1.45\r\nServer: Docker/26.1.3 (linux)\r\n\r\n", "docker", "26.1.3");
  expect(Probe::Http, "RTSP/1.0 400 Bad Request\r\n\r\n", "rtsp", "1.0");
  expect(Probe::Http, "-ERR wrong number of arguments for 'get' command\r\n", "redis");
  auto m = db_->match(Probe::Http, "HTTP/1.1 200 OK\r\nServer: nginx/1.24.0\r\n\r\n");
  ASSERT_TRUE(m);
  EXPECT_EQ(m->signature->confidence, Confidence::High);  // versioned signature wins over the generic one
}

TEST_F(RepoSignatures, PortHints) {
  ASSERT_TRUE(db_->portHint(443));
  EXPECT_TRUE(db_->portHint(443)->tls);
  EXPECT_EQ(db_->portHint(22)->service, "ssh");
  EXPECT_EQ(db_->portHint(1), nullptr);
}
