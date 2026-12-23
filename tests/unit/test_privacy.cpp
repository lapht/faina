// SPDX-License-Identifier: GPL-3.0-or-later
// "What your devices reveal" (#28): rules as data, classification, mDNS service types
// to instances with SRV/TXT, SSDP descriptions only from the announcing host. Fake
// responders on 127.0.0.1; names and identifiers are invented.
#include <gtest/gtest.h>

#include <fstream>
#include <nlohmann/json.hpp>
#include <regex>

#include "dns_build.hpp"
#include "fake_server.hpp"
#include "faina/privacy.hpp"

using namespace faina;
using namespace faina::test;

namespace {

const std::string kRoot = FAINA_SOURCE_DIR;

std::vector<PrivacyRule> rules() {
  auto r = loadPrivacyRules(kRoot + "/data/privacy/rules.json");
  EXPECT_TRUE(r) << (r ? "" : paramValue(r.error().params, "reason"));
  return r ? r.value() : std::vector<PrivacyRule>{};
}

const Revealed* find(const PrivacyDevice& d, const std::string& category, const std::string& value) {
  for (const auto& r : d.revealed)
    if (r.category == category && r.item.value == value) return &r;
  return nullptr;
}

// Answers by question name, like a small Bonjour host.
std::string mdnsReply(const std::string& req) {
  auto q = parseDnsMessage(reinterpret_cast<const std::uint8_t*>(req.data()), req.size());
  if (!q || q->questions.empty()) return {};
  const std::string& name = q->questions[0];
  if (name == "_services._dns-sd._udp.local")
    return dnsResponse(0, 0x8400, "", 0,
                       {rrPtr(name, "_ipp._tcp.local"), rrPtr(name, "_airplay._tcp.local")});
  if (name == "_ipp._tcp.local")
    return dnsResponse(0, 0x8400, "", 0, {rrPtr(name, "Anna's Printer._ipp._tcp.local")},
                       {rrSrv("Anna's Printer._ipp._tcp.local", 631, "Annas-Printer.local"),
                        rrTxt("Anna's Printer._ipp._tcp.local",
                              {"txtvers=1", "ty=Faina Test Printer 9000", "note=Anna's study", "adminurl=http://192.0.2.7/admin",
                               "UUID=12345678-90ab-cdef-1234-567890abcdef", "Color=T"}),
                        rrA("Annas-Printer.local", 192, 0, 2, 7)});
  if (name == "_airplay._tcp.local") return dnsResponse(0, 0x8400, "", 0, {rrPtr(name, "Living Room._airplay._tcp.local")});
  if (name == "Living Room._airplay._tcp.local")
    return dnsResponse(0, 0x8400, "", 0,
                       {rrTxt(name, {"deviceid=02:00:00:AA:BB:CC", "model=TestTV1,1", "srcvers=1.2.3", "features=0x1"})});
  return {};
}

const char* kDescription = R"(<?xml version="1.0"?>
<root xmlns="urn:schemas-upnp-org:device-1-0"><device>
 <deviceType>urn:schemas-upnp-org:device:MediaRenderer:1</deviceType>
 <friendlyName>Anna's TV</friendlyName><manufacturer>Faina Tests</manufacturer><modelName>TV-9</modelName>
 <serialNumber>SN-0000-TEST</serialNumber><UDN>uuid:00000000-0000-0000-0000-000000000001</UDN>
 <presentationURL>/setup/index.html</presentationURL>
</device></root>)";

struct FakeNetwork {
  std::atomic<int> descriptionFetches{0};
  FakeTcpServer http{[this](int fd) {
    ++descriptionFetches;
    FakeTcpServer::readSome(fd, 1000, 1);
    std::string body = kDescription;
    FakeTcpServer::sendAll(fd, "HTTP/1.1 200 OK\r\nContent-Type: text/xml\r\nContent-Length: " + std::to_string(body.size()) +
                                   "\r\nConnection: close\r\n\r\n" + body);
  }};
  FakeUdpServer mdns{mdnsReply};
  FakeUdpServer ssdp{[this](const std::string& req) {
    if (req.find("M-SEARCH") == std::string::npos) return std::string();
    return "HTTP/1.1 200 OK\r\nST: upnp:rootdevice\r\nSERVER: TestOS/2.1 UPnP/1.0 TestRenderer/9.9\r\nLOCATION: http://127.0.0.1:" +
           std::to_string(http.port()) + "/desc.xml\r\n\r\n";
  }};
  FakeUdpServer elsewhere{[](const std::string& req) {
    if (req.find("M-SEARCH") == std::string::npos) return std::string();
    return std::string("HTTP/1.1 200 OK\r\nST: upnp:rootdevice\r\nLOCATION: http://198.51.100.9:80/desc.xml\r\n\r\n");
  }};

  PrivacyOptions options(bool otherHost = false) const {
    PrivacyOptions o;
    o.mdns.destination = Endpoint{Ipv4{0x7F000001u}, mdns.port()};
    o.ssdp.destination = Endpoint{Ipv4{0x7F000001u}, otherHost ? elsewhere.port() : ssdp.port()};
    o.listenMs = 250;
    o.http.connectTimeoutMs = 1000;
    o.http.totalTimeoutMs = 2000;
    return o;
  }
};

}  // namespace

TEST(Privacy, RulesAreDataWithSourcesAndUncertainty) {
  auto rs = rules();
  ASSERT_GE(rs.size(), 10u);
  std::set<std::string> categories;
  for (const auto& r : rs) {
    EXPECT_FALSE(r.source.empty()) << r.id;
    EXPECT_TRUE(r.uncertainty == "low" || r.uncertainty == "medium" || r.uncertainty == "high") << r.id;
    categories.insert(r.category);
  }
  for (const auto& c : privacyCategories()) EXPECT_TRUE(categories.count(c)) << c;  // every category has a rule
  EXPECT_FALSE(parsePrivacyRules("{\"schema\":\"faina.privacy_rules\",\"schema_version\":1,\"rules\":[{\"id\":\"x\","
                                 "\"where\":\"txt\",\"category\":\"unique_id\",\"uncertainty\":\"low\"}]}"));  // no source
  EXPECT_FALSE(parsePrivacyRules("{\"schema\":\"faina.privacy_rules\",\"schema_version\":1,\"rules\":[{\"id\":\"x\","
                                 "\"where\":\"dns\",\"category\":\"unique_id\",\"uncertainty\":\"low\",\"source\":\"s\"}]}"));
}

TEST(Privacy, ValueTests) {
  for (const char* yes : {"Anna's iPhone", "Anna’s TV", "Annas-MacBook-Pro", "iPhone di Anna", "Marco's-iPad"})
    EXPECT_TRUE(looksLikeOwnerName(yes)) << yes;
  for (const char* no : {"Living Room", "Office printer", "iPhone", "Kids Room TV", "Brother HL-L2350DW series"})
    EXPECT_FALSE(looksLikeOwnerName(no)) << no;
  EXPECT_TRUE(looksLikeMac("02:00:00:aa:bb:cc"));
  EXPECT_TRUE(looksLikeMac("02-00-00-AA-BB-CC"));
  EXPECT_TRUE(looksLikeMac("020000aabbcc"));
  EXPECT_FALSE(looksLikeMac("02:00:00:aa:bb"));
  EXPECT_FALSE(looksLikeMac("hello world!"));
}

TEST(Privacy, FollowsServicesToInstancesAndReadsDescriptions) {
  FakeNetwork net;
  PrivacyReport rep = inspectPrivacy(posixPlatform(), rules(), net.options());
  ASSERT_EQ(rep.devices.size(), 1u);  // everything answered from 127.0.0.1
  const PrivacyDevice& d = rep.devices[0];
  EXPECT_EQ(rep.serviceTypes, 2u);
  EXPECT_EQ(rep.instances, 2u);
  EXPECT_EQ(rep.descriptions, 1u);
  // Personal names: an instance name, a host name, a printer note, a UPnP friendlyName.
  EXPECT_TRUE(find(d, "personal_name", "Anna's Printer"));
  EXPECT_TRUE(find(d, "personal_name", "Annas-Printer"));
  EXPECT_TRUE(find(d, "personal_name", "Anna's study"));
  EXPECT_TRUE(find(d, "personal_name", "Anna's TV"));
  EXPECT_FALSE(find(d, "personal_name", "Living Room"));
  // Unique identifiers, with the TXT record fetched separately for the AirPlay instance.
  EXPECT_TRUE(find(d, "unique_id", "02:00:00:AA:BB:CC"));
  EXPECT_TRUE(find(d, "unique_id", "12345678-90ab-cdef-1234-567890abcdef"));
  EXPECT_TRUE(find(d, "unique_id", "SN-0000-TEST"));
  // Model and firmware, paths, services.
  EXPECT_TRUE(find(d, "model_firmware", "Faina Test Printer 9000"));
  EXPECT_TRUE(find(d, "model_firmware", "1.2.3"));
  EXPECT_TRUE(find(d, "model_firmware", "TestOS/2.1 UPnP/1.0 TestRenderer/9.9"));
  EXPECT_TRUE(find(d, "internal_path", "http://192.0.2.7/admin"));
  EXPECT_TRUE(find(d, "internal_path", "/setup/index.html"));
  EXPECT_TRUE(find(d, "services", "_ipp._tcp"));
  // Every classified item names its rule and uncertainty.
  for (const auto& r : d.revealed) {
    EXPECT_FALSE(r.ruleId.empty());
    EXPECT_FALSE(r.uncertainty.empty());
  }
  bool personal = false;
  for (const auto& f : rep.findings) personal |= f.id == "privacy_personal_name";
  EXPECT_TRUE(personal);
}

TEST(Privacy, DescriptionsOnlyFromTheAnnouncingHost) {
  FakeNetwork net;
  PrivacyOptions o = net.options(/*otherHost=*/true);
  o.useMdns = false;
  PrivacyReport rep = inspectPrivacy(posixPlatform(), rules(), o);
  EXPECT_EQ(rep.skippedOtherHost, 1u);
  EXPECT_EQ(rep.descriptions, 0u);
  EXPECT_EQ(net.descriptionFetches.load(), 0);
  ASSERT_FALSE(rep.notes.empty());
  EXPECT_EQ(rep.notes[0].id, "note.privacy_other_host");
}

TEST(Privacy, HostileValuesAreSanitizedAndBounded) {
  std::map<std::uint32_t, PrivacyDevice> devices;
  std::vector<MdnsAnswer> answers(1);
  answers[0].from = Ipv4{0x7F000001u};
  DnsRecord txt;
  txt.name = "x._ipp._tcp.local";
  txt.type = 16;
  txt.txt = {"note=\x1b[2Jbad", "serialnumber=" + std::string(240, 'A'), "=novalue", "flag"};
  answers[0].message.records.push_back(txt);
  collectMdns(answers, devices);
  const auto& obs = devices.begin()->second.observed;
  ASSERT_EQ(obs.size(), 2u);
  for (const auto& o : obs) {
    EXPECT_EQ(o.value.find('\x1b'), std::string::npos);
    EXPECT_LE(o.value.size(), 210u);
  }
  EXPECT_TRUE(descriptionItems("<!DOCTYPE x><root/>", "d").empty());
  EXPECT_TRUE(descriptionItems("<other><device><serialNumber>1</serialNumber></device></other>", "d").empty());
}

TEST(Privacy, TextsNeverSayTheDataIsVisibleFromTheInternet) {
  // "Internet" may appear only in sentences that say it is NOT visible from there.
  for (const char* loc : {"en-US", "it"}) {
    std::ifstream in(kRoot + "/resources/i18n/" + loc + "/privacy.json");
    ASSERT_TRUE(in) << loc;
    auto j = nlohmann::json::parse(in);
    std::vector<std::pair<std::string, std::string>> all;
    std::function<void(const nlohmann::json&, const std::string&)> walk = [&](const nlohmann::json& v, const std::string& k) {
      if (v.is_object())
        for (auto it = v.begin(); it != v.end(); ++it) walk(it.value(), k + "." + it.key());
      else if (v.is_string())
        all.push_back({k, v.get<std::string>()});
    };
    walk(j, "privacy");
    std::regex internet("internet", std::regex::icase), negated("not|non |never|mai", std::regex::icase);
    for (const auto& [key, text] : all)
      if (std::regex_search(text, internet)) EXPECT_TRUE(std::regex_search(text, negated)) << loc << " " << key << ": " << text;
  }
}
