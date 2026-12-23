// SPDX-License-Identifier: GPL-3.0-or-later
// Split-horizon DNS check (#27) with fake resolvers on 127.0.0.1 only.
#include <gtest/gtest.h>

#include <algorithm>
#include <map>

#include "dns_build.hpp"
#include "fake_server.hpp"
#include "faina/dns_check.hpp"

using namespace faina;
using namespace faina::test;

namespace {

struct Answer {
  std::uint16_t rcode = 0;
  std::vector<DnsRr> records;
};

// A resolver that answers from a table; unknown names get NXDOMAIN, or an address when
// `rewriteNx` is set (the "helpful" search page some providers inject).
struct FakeResolver {
  std::map<std::string, Answer> table;
  bool rewriteNx = false;
  bool wrongId = false;
  std::atomic<int> queries{0};
  FakeUdpServer udp{[this](const std::string& req) { return reply(req); }};

  std::string reply(const std::string& req) {
    ++queries;
    auto q = parseDnsMessage(reinterpret_cast<const std::uint8_t*>(req.data()), req.size());
    if (!q || q->questions.empty()) return std::string();
    std::uint16_t id = static_cast<std::uint16_t>(wrongId ? q->id + 1 : q->id);
    const std::string& name = q->questions[0];
    auto it = table.find(name);
    if (it != table.end()) return dnsResponse(id, static_cast<std::uint16_t>(0x8180 | it->second.rcode), name, 1, it->second.records);
    if (rewriteNx) return dnsResponse(id, 0x8180, name, 1, {rrA(name, 198, 51, 100, 77, 60)});
    return dnsResponse(id, 0x8183, name, 1, {});
  }
  Endpoint endpoint() const { return Endpoint{Ipv4{0x7F000001u}, udp.port()}; }
};

const DnsNameResult* result(const DnsCheckReport& r, const std::string& name) {
  for (const auto& n : r.names)
    if (n.name == name) return &n;
  return nullptr;
}

std::size_t count(const DnsCheckReport& r, const std::string& id) {
  return static_cast<std::size_t>(std::count_if(r.findings.begin(), r.findings.end(), [&](const Finding& f) { return f.id == id; }));
}

}  // namespace

TEST(DnsCheck, NamesKindsAndValidity) {
  EXPECT_EQ(nameKind("nas.home.arpa"), NameKind::Internal);
  EXPECT_EQ(nameKind("router"), NameKind::Internal);
  EXPECT_EQ(nameKind("printer.lan."), NameKind::Internal);
  EXPECT_EQ(nameKind("www.example.com"), NameKind::Public);
  EXPECT_TRUE(validDnsName("a-b_c.example.com"));
  EXPECT_FALSE(validDnsName(""));
  EXPECT_FALSE(validDnsName("a..b"));
  EXPECT_FALSE(validDnsName("bad name.com"));
  EXPECT_FALSE(validDnsName(std::string(64, 'a') + ".com"));
  std::string q = buildDnsQuery(0x1234, "www.example.com", 1);
  auto m = parseDnsMessage(reinterpret_cast<const std::uint8_t*>(q.data()), q.size());
  ASSERT_TRUE(m);
  EXPECT_EQ(m->id, 0x1234);
  EXPECT_EQ(m->flags, 0x0100);  // RD, not a response
  EXPECT_EQ(m->questionTypes[0], 1);
}

TEST(DnsCheck, ParsesRcodeCnameAndTtl) {
  FakeResolver r;
  r.table["www.example.com"] = {0, {rrCname("www.example.com", "edge.example.net", 300), rrA("edge.example.net", 192, 0, 2, 80, 30),
                                    rrA("edge.example.net", 192, 0, 2, 81, 20)}};
  DnsLookup l = lookupA(posixPlatform(), r.endpoint(), "www.example.com", 1000);
  ASSERT_TRUE(l.answered) << l.error;
  EXPECT_EQ(l.rcode, 0);
  ASSERT_EQ(l.cnames.size(), 1u);
  EXPECT_EQ(l.cnames[0], "edge.example.net");
  ASSERT_EQ(l.addresses.size(), 2u);
  EXPECT_EQ(l.ttl, 20u);
  DnsLookup nx = lookupA(posixPlatform(), r.endpoint(), "nothing.example.com", 1000);
  ASSERT_TRUE(nx.answered);
  EXPECT_EQ(nx.rcode, 3);
  EXPECT_TRUE(nx.addresses.empty());
}

TEST(DnsCheck, IgnoresAnswersThatDoNotMatchTheQuery) {
  FakeResolver r;
  r.wrongId = true;  // a spoofed or stale answer
  r.table["www.example.com"] = {0, {rrA("www.example.com", 192, 0, 2, 1)}};
  DnsLookup l = lookupA(posixPlatform(), r.endpoint(), "www.example.com", 600);
  EXPECT_FALSE(l.answered);
  EXPECT_EQ(l.error, "error.dns_timeout");
  EXPECT_EQ(r.queries.load(), 2);  // one retry
  // Nothing listening: a timeout, not an answer.
  DnsLookup none = lookupA(posixPlatform(), Endpoint{Ipv4{0x7F000001u}, closedPort()}, "www.example.com", 400);
  EXPECT_FALSE(none.answered);
}

TEST(DnsCheck, SameAnswersAreFine) {
  FakeResolver local, other;
  for (auto* r : {&local, &other}) r->table["www.example.com"] = {0, {rrA("www.example.com", 192, 0, 2, 10)}};
  DnsCheckOptions o;
  o.local = local.endpoint();
  o.other = other.endpoint();
  o.names = {"www.example.com"};
  DnsCheckReport rep = checkDns(posixPlatform(), o);
  ASSERT_EQ(rep.names.size(), 1u);
  EXPECT_FALSE(rep.names[0].differs);
  EXPECT_TRUE(rep.findings.empty());
  ASSERT_TRUE(rep.probe);
  EXPECT_EQ(rep.probe->local.rcode, 3);
}

TEST(DnsCheck, DifferenceAloneIsInformation) {
  FakeResolver local, other;
  local.table["cdn.example.com"] = {0, {rrA("cdn.example.com", 192, 0, 2, 10)}};
  other.table["cdn.example.com"] = {0, {rrA("cdn.example.com", 192, 0, 2, 20)}};
  DnsCheckOptions o;
  o.local = local.endpoint();
  o.other = other.endpoint();
  o.names = {"cdn.example.com"};
  o.probeNonexistent = false;
  DnsCheckReport rep = checkDns(posixPlatform(), o);
  ASSERT_EQ(rep.findings.size(), 1u);
  EXPECT_EQ(rep.findings[0].id, "dns_answers_differ");
  EXPECT_EQ(rep.findings[0].severity, Severity::Info);
  ASSERT_FALSE(rep.names[0].notes.empty());
  EXPECT_EQ(rep.names[0].notes[0].id, "note.dns_load_balancing");
}

TEST(DnsCheck, InternalNameAnsweredByAPublicResolver) {
  // Evaluated on lookups: the "other" resolver is a public address (documentation range).
  DnsCheckReport r;
  r.local = Endpoint{*Ipv4::parse("192.168.1.1"), 53};
  r.other = Endpoint{*Ipv4::parse("203.0.113.53"), 53};
  DnsNameResult n;
  n.name = "nas.home.arpa";
  n.kind = NameKind::Internal;
  n.local.answered = true;
  n.local.rcode = 0;
  n.local.addresses = {*Ipv4::parse("192.168.1.20")};
  DnsLookup pub;
  pub.answered = true;
  pub.rcode = 0;
  pub.addresses = {*Ipv4::parse("198.51.100.5")};
  n.other = pub;
  r.names.push_back(n);
  evaluateDns(r);
  EXPECT_EQ(count(r, "dns_internal_name_public"), 1u);
  EXPECT_EQ(count(r, "dns_answers_differ"), 1u);
  // The same with a second resolver inside the network is not a leak.
  r.other = Endpoint{*Ipv4::parse("192.168.1.2"), 53};
  evaluateDns(r);
  EXPECT_EQ(count(r, "dns_internal_name_public"), 0u);
}

TEST(DnsCheck, PublicNamePointingInsideAndSplitHorizonNote) {
  FakeResolver local, other;
  local.table["intranet.example.com"] = {0, {rrA("intranet.example.com", 192, 168, 1, 50)}};
  local.table["nas.home.arpa"] = {0, {rrA("nas.home.arpa", 192, 168, 1, 20)}};
  DnsCheckOptions o;
  o.local = local.endpoint();
  o.other = other.endpoint();
  o.names = {"intranet.example.com", "nas.home.arpa"};
  o.probeNonexistent = false;
  DnsCheckReport rep = checkDns(posixPlatform(), o);
  EXPECT_EQ(count(rep, "dns_public_name_private_address"), 1u);
  const DnsNameResult* nas = result(rep, "nas.home.arpa");
  ASSERT_TRUE(nas);
  bool split = false;
  for (const auto& n : nas->notes) split |= n.id == "note.dns_split_horizon";
  EXPECT_TRUE(split);
}

TEST(DnsCheck, ResolverThatAnswersForNamesThatDoNotExist) {
  FakeResolver local, other;
  local.rewriteNx = true;
  DnsCheckOptions o;
  o.local = local.endpoint();
  o.other = other.endpoint();
  DnsCheckReport rep = checkDns(posixPlatform(), o);
  ASSERT_TRUE(rep.probe);
  EXPECT_NE(rep.probe->name.find("faina-"), std::string::npos);
  EXPECT_EQ(count(rep, "dns_nxdomain_rewritten"), 1u);  // only the local one rewrites
  EXPECT_EQ(rep.findings[0].target, "127.0.0.1");
}

TEST(DnsCheck, NoSecondResolverUnlessChosen) {
  FakeResolver local;
  local.table["www.example.com"] = {0, {rrA("www.example.com", 192, 0, 2, 10)}};
  DnsCheckOptions o;
  o.local = local.endpoint();
  o.names = {"www.example.com", "bad name"};
  DnsCheckReport rep = checkDns(posixPlatform(), o);
  ASSERT_EQ(rep.names.size(), 1u);  // invalid names are not sent
  EXPECT_FALSE(rep.names[0].other);
  EXPECT_FALSE(rep.other);
}

TEST(DnsCheck, Cancel) {
  FakeResolver local;
  CancelToken c;
  c.cancel();
  DnsCheckOptions o;
  o.local = local.endpoint();
  o.names = {"a.example.com", "b.example.com"};
  DnsCheckReport rep = checkDns(posixPlatform(), o, &c);
  EXPECT_TRUE(rep.cancelled);
  EXPECT_TRUE(rep.names.empty());
  EXPECT_EQ(local.queries.load(), 0);
}
