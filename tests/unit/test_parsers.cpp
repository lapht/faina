// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "dns_build.hpp"

#include "faina/parsers.hpp"
#include "faina/tls.hpp"

using namespace faina;

TEST(HttpHead, ParsesStatusAndHeaders) {
  std::string r =
      "HTTP/1.1 301 Moved Permanently\r\nServer: nginx/1.18.0\r\nLocation: https://example.test/\r\n"
      "X-Folded: a\r\n  b\r\nset-cookie: a=1\r\nSet-Cookie: b=2\r\n\r\nbody";
  auto h = parseHttpHead(r);
  ASSERT_TRUE(h);
  EXPECT_TRUE(h->complete);
  EXPECT_EQ(h->status, 301);
  EXPECT_EQ(h->reason, "Moved Permanently");
  EXPECT_EQ(*h->get("SERVER"), "nginx/1.18.0");
  EXPECT_EQ(*h->get("x-folded"), "a b");
  EXPECT_EQ(h->getAll("set-cookie").size(), 2u);
  EXPECT_FALSE(h->get("missing"));
}

TEST(HttpHead, RejectsGarbageAndHandlesPartial) {
  EXPECT_FALSE(parseHttpHead(""));
  EXPECT_FALSE(parseHttpHead("SSH-2.0-OpenSSH_9.6\r\n"));
  EXPECT_FALSE(parseHttpHead("HTTP/1.1 abc OK\r\n\r\n"));
  EXPECT_FALSE(parseHttpHead("HTTP/1.1 99 Low\r\n\r\n"));
  auto partial = parseHttpHead("HTTP/1.0 200 OK\r\nServer: x");
  ASSERT_TRUE(partial);
  EXPECT_FALSE(partial->complete);
  EXPECT_TRUE(httpHeadComplete("HTTP/1.0 200 OK\n\n"));
  EXPECT_FALSE(httpHeadComplete("HTTP/1.0 200 OK\r\n"));
  std::string many = "HTTP/1.1 200 OK\r\n";
  for (int i = 0; i < 500; ++i) many += "X-" + std::to_string(i) + ": v\r\n";
  many += "\r\n";
  auto h = parseHttpHead(many);
  ASSERT_TRUE(h);
  EXPECT_LE(h->headers.size(), kMaxHttpHeaders);
}

namespace {
std::string bytes(std::initializer_list<int> v) {
  std::string s;
  for (int b : v) s += static_cast<char>(b);
  return s;
}
std::string name(const std::string& dotted) {
  std::string out;
  std::size_t start = 0;
  while (start < dotted.size()) {
    auto dot = dotted.find('.', start);
    auto end = dot == std::string::npos ? dotted.size() : dot;
    out += static_cast<char>(end - start);
    out += dotted.substr(start, end - start);
    start = end + 1;
  }
  return out + '\0';
}
}  // namespace

TEST(Dns, ParsesMdnsAnswerWithCompression) {
  // Response: PTR _services._dns-sd._udp.local -> _ipp._tcp.local, plus A printer.local
  std::string m = bytes({0, 0, 0x84, 0, 0, 0, 0, 2, 0, 0, 0, 0});
  std::size_t q = m.size();
  m += name("_services._dns-sd._udp.local");
  m += bytes({0, 12, 0, 1, 0, 0, 0, 120});
  std::string target = bytes({4}) + "_ipp" + bytes({4}) + "_tcp" + bytes({0xC0, static_cast<int>(q + 23)});  // ".local" via pointer
  m += bytes({0, static_cast<int>(target.size())}) + target;
  m += name("printer.local");
  m += bytes({0, 1, 0x80, 1, 0, 0, 0, 120, 0, 4, 192, 0, 2, 7});
  auto msg = parseDnsMessage(reinterpret_cast<const std::uint8_t*>(m.data()), m.size());
  ASSERT_TRUE(msg);
  ASSERT_EQ(msg->records.size(), 2u);
  EXPECT_EQ(msg->records[0].name, "_services._dns-sd._udp.local");
  EXPECT_EQ(msg->records[0].target, "_ipp._tcp.local");
  EXPECT_EQ(msg->records[1].a->str(), "192.0.2.7");
}

TEST(Dns, RejectsLoopsAndTruncation) {
  // Answer name is a pointer to itself.
  std::string loop = bytes({0, 0, 0x84, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4, 1, 2, 3, 4});
  EXPECT_FALSE(parseDnsMessage(reinterpret_cast<const std::uint8_t*>(loop.data()), loop.size()));
  std::string trunc = bytes({0, 0, 0x84, 0, 0, 0, 0, 1, 0, 0, 0, 0, 3, 'a', 'b'});
  EXPECT_FALSE(parseDnsMessage(reinterpret_cast<const std::uint8_t*>(trunc.data()), trunc.size()));
  EXPECT_FALSE(parseDnsMessage(nullptr, 0));
  std::string q = buildMdnsQuery("_services._dns-sd._udp.local", 12);
  ASSERT_GT(q.size(), 12u);
  EXPECT_EQ(static_cast<unsigned char>(q[q.size() - 2]), 0x80);  // QU bit
  EXPECT_TRUE(buildMdnsQuery(std::string(64, 'a') + ".local", 1).empty());
}

TEST(Dns, TxtRecordsAndEntries) {
  using namespace faina::test;
  std::string m = dnsResponse(0, 0x8400, "", 0,
                              {rrTxt("Office._ipp._tcp.local", {"txtvers=1", "ty=Faina Test Printer", "Color=T", "Duplex", "=bad", ""})});
  auto msg = parseDnsMessage(reinterpret_cast<const std::uint8_t*>(m.data()), m.size());
  ASSERT_TRUE(msg);
  ASSERT_EQ(msg->records.size(), 1u);
  ASSERT_EQ(msg->records[0].txt.size(), 5u);  // the empty string is skipped
  auto ty = parseTxtEntry(msg->records[0].txt[1]);
  ASSERT_TRUE(ty);
  EXPECT_EQ(ty->key, "ty");
  EXPECT_EQ(ty->value, "Faina Test Printer");
  EXPECT_EQ(parseTxtEntry("Color=T")->key, "color");
  auto flag = parseTxtEntry("Duplex");
  ASSERT_TRUE(flag);
  EXPECT_FALSE(flag->hasValue);
  EXPECT_FALSE(parseTxtEntry("=bad"));
  EXPECT_FALSE(parseTxtEntry(std::string("k\x01ey=v")));
  // A string longer than the RDATA is rejected.
  std::string bad = dnsResponse(0, 0x8400, "", 0, {DnsRr{"x.local", 16, 120, std::string("\x09" "abc")}});
  EXPECT_FALSE(parseDnsMessage(reinterpret_cast<const std::uint8_t*>(bad.data()), bad.size()));
  // At most kMaxTxtStrings strings are kept.
  std::vector<std::string> many(100, "k=v");
  std::string big = dnsResponse(0, 0x8400, "", 0, {rrTxt("x.local", many)});
  auto bm = parseDnsMessage(reinterpret_cast<const std::uint8_t*>(big.data()), big.size());
  ASSERT_TRUE(bm);
  EXPECT_EQ(bm->records[0].txt.size(), kMaxTxtStrings);
}

namespace {
// Builds a ServerHello record: version, cipher, optional supported_versions.
std::string serverHello(int legacy, int cipher, int selected = 0, bool hrr = false) {
  std::string body = bytes({legacy >> 8, legacy & 0xFF});
  if (hrr) {
    body += bytes({0xCF, 0x21, 0xAD, 0x74, 0xE5, 0x9A, 0x61, 0x11, 0xBE, 0x1D, 0x8C, 0x02, 0x1E, 0x65, 0xB8, 0x91,
                   0xC2, 0xA2, 0x11, 0x16, 0x7A, 0xBB, 0x8C, 0x5E, 0x07, 0x9E, 0x09, 0xE2, 0xC8, 0xA8, 0x33, 0x9C});
  } else {
    body += std::string(32, '\x11');
  }
  body += bytes({0});                          // session id
  body += bytes({cipher >> 8, cipher & 0xFF});  // cipher
  body += bytes({0});                          // compression
  if (selected) body += bytes({0, 6, 0, 0x2B, 0, 2, selected >> 8, selected & 0xFF});
  std::string hs = bytes({2, 0, static_cast<int>(body.size() >> 8), static_cast<int>(body.size() & 0xFF)}) + body;
  return bytes({22, 3, 3, static_cast<int>(hs.size() >> 8), static_cast<int>(hs.size() & 0xFF)}) + hs;
}
TlsReply parse(const std::string& s) { return parseTlsReply(reinterpret_cast<const std::uint8_t*>(s.data()), s.size()); }
}  // namespace

TEST(TlsReply, ClassifiesServerReplies) {
  auto r12 = parse(serverHello(0x0303, 0xC02F));
  EXPECT_EQ(r12.kind, TlsReplyKind::ServerHello);
  EXPECT_EQ(r12.selectedVersion, 0x0303);
  EXPECT_EQ(r12.cipherSuite, 0xC02F);
  auto r13 = parse(serverHello(0x0303, 0x1301, 0x0304));
  EXPECT_EQ(r13.selectedVersion, 0x0304);
  EXPECT_EQ(parse(serverHello(0x0303, 0x1301, 0x0304, true)).kind, TlsReplyKind::HelloRetryRequest);
  auto alert = parse(bytes({21, 3, 1, 0, 2, 2, 70}));
  EXPECT_EQ(alert.kind, TlsReplyKind::Alert);
  EXPECT_EQ(alert.alertDescription, 70);
  EXPECT_EQ(parse("HTTP/1.1 400 Bad Request\r\n").kind, TlsReplyKind::NotTls);
  EXPECT_EQ(parse(bytes({22, 3, 3})).kind, TlsReplyKind::Incomplete);
  std::string sh = serverHello(0x0301, 0x002F);
  EXPECT_EQ(parse(sh.substr(0, sh.size() - 3)).kind, TlsReplyKind::Incomplete);
}

TEST(TlsReply, ReassemblesFragmentedHandshake) {
  std::string rec = serverHello(0x0303, 0xC02B);
  std::string hs = rec.substr(5);
  std::string a = hs.substr(0, 10), b = hs.substr(10);
  std::string two = bytes({22, 3, 3, 0, static_cast<int>(a.size())}) + a + bytes({22, 3, 3, 0, static_cast<int>(b.size())}) + b;
  auto r = parse(two);
  EXPECT_EQ(r.kind, TlsReplyKind::ServerHello);
  EXPECT_EQ(r.cipherSuite, 0xC02B);
}

TEST(ClientHello, IsWellFormed) {
  std::uint8_t rnd[64] = {};
  for (std::uint16_t v : {kSsl30, kTls10, kTls11, kTls12, kTls13}) {
    std::string ch = buildClientHello(v, v, "printer.home.arpa", rnd);
    ASSERT_GT(ch.size(), 45u);
    EXPECT_EQ(static_cast<unsigned char>(ch[0]), 22);
    std::size_t rlen = (static_cast<unsigned char>(ch[3]) << 8) | static_cast<unsigned char>(ch[4]);
    EXPECT_EQ(rlen + 5, ch.size());
    EXPECT_EQ(static_cast<unsigned char>(ch[5]), 1);  // client_hello
    std::size_t hlen = (static_cast<unsigned char>(ch[6]) << 16) | (static_cast<unsigned char>(ch[7]) << 8) |
                       static_cast<unsigned char>(ch[8]);
    EXPECT_EQ(hlen + 4, rlen);
    int legacy = (static_cast<unsigned char>(ch[9]) << 8) | static_cast<unsigned char>(ch[10]);
    EXPECT_EQ(legacy, v >= kTls13 ? kTls12 : v);
    bool hasSni = ch.find("printer.home.arpa") != std::string::npos;
    EXPECT_EQ(hasSni, v != kSsl30);
  }
}
