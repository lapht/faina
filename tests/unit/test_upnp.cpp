// SPDX-License-Identifier: GPL-3.0-or-later
// UPnP port map inspector (#25) against a fake router on 127.0.0.1 (SSDP over UDP,
// description and SOAP over HTTP), and the bounded XML parser it uses.
#include <gtest/gtest.h>

#include <atomic>
#include <functional>
#include <regex>

#include "fake_server.hpp"
#include "faina/upnp.hpp"

using namespace faina;
using faina::test::FakeTcpServer;
using faina::test::FakeUdpServer;

namespace {

const char* kDescription = R"(<?xml version="1.0"?>
<root xmlns="urn:schemas-upnp-org:device-1-0">
 <specVersion><major>1</major><minor>0</minor></specVersion>
 <device>
  <deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType>
  <friendlyName>Test Router &amp; Co</friendlyName>
  <manufacturer>Faina Tests</manufacturer>
  <modelName>FR-1</modelName>
  <deviceList><device><deviceList><device>
   <serviceList><service>
    <serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>
    <controlURL>/ctl/IPConn</controlURL>
   </service></serviceList>
  </device></deviceList></device></deviceList>
 </device>
</root>)";

std::string fault(int code) {
  return "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"><s:Body><s:Fault>"
         "<faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring><detail>"
         "<UPnPError xmlns=\"urn:schemas-upnp-org:control-1-0\"><errorCode>" +
         std::to_string(code) + "</errorCode><errorDescription>x</errorDescription></UPnPError></detail></s:Fault></s:Body></s:Envelope>";
}

std::string entry(int ext, const char* proto, const char* client, int internal, const char* desc, int lease = 0) {
  return "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"><s:Body>"
         "<u:GetGenericPortMappingEntryResponse xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
         "<NewRemoteHost></NewRemoteHost><NewExternalPort>" +
         std::to_string(ext) + "</NewExternalPort><NewProtocol>" + proto + "</NewProtocol><NewInternalPort>" +
         std::to_string(internal) + "</NewInternalPort><NewInternalClient>" + client +
         "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>" + desc +
         "</NewPortMappingDescription><NewLeaseDuration>" + std::to_string(lease) +
         "</NewLeaseDuration></u:GetGenericPortMappingEntryResponse></s:Body></s:Envelope>";
}

std::string http(int status, const std::string& body) {
  return "HTTP/1.1 " + std::to_string(status) + " X\r\nContent-Type: text/xml\r\nContent-Length: " + std::to_string(body.size()) +
         "\r\nConnection: close\r\n\r\n" + body;
}

// A router: description at /desc.xml, SOAP answers from `soap(index)` -> (status, body).
struct FakeRouter {
  using Soap = std::function<std::pair<int, std::string>(int index)>;
  std::string description;
  Soap soap;
  std::string locationHost = "127.0.0.1";
  std::atomic<int> requests{0};
  FakeTcpServer tcp{[this](int fd) { serve(fd); }};
  FakeUdpServer udp{[this](const std::string& req) {
    if (req.find("M-SEARCH") == std::string::npos || req.find("InternetGatewayDevice") == std::string::npos) return std::string();
    return "HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=120\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n"
           "USN: uuid:test::urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\nSERVER: Test/1.0 UPnP/1.0 FR/1\r\n"
           "LOCATION: http://" +
           locationHost + ":" + std::to_string(tcp.port()) + "/desc.xml\r\n\r\n";
  }};

  FakeRouter(std::string desc, Soap s) : description(std::move(desc)), soap(std::move(s)) {}

  void serve(int fd) {
    ++requests;
    std::string req = FakeTcpServer::readSome(fd, 2000, 1);
    while (req.find("\r\n\r\n") == std::string::npos) {
      std::string more = FakeTcpServer::readSome(fd, 500, 1);
      if (more.empty()) break;
      req += more;
    }
    if (req.rfind("GET /desc.xml", 0) == 0) {
      FakeTcpServer::sendAll(fd, http(200, description));
      return;
    }
    // POST: read the body, find the index.
    std::smatch m;
    std::regex len("Content-Length: (\\d+)", std::regex::icase);
    std::size_t want = 0;
    if (std::regex_search(req, m, len)) want = std::stoul(m[1]);
    std::size_t bodyAt = req.find("\r\n\r\n") + 4;
    while (req.size() - bodyAt < want) {
      std::string more = FakeTcpServer::readSome(fd, 500, 1);
      if (more.empty()) break;
      req += more;
    }
    std::regex idx("<NewPortMappingIndex>(\\d+)</NewPortMappingIndex>");
    int index = std::regex_search(req, m, idx) ? std::stoi(m[1]) : -1;
    auto [status, body] = soap(index);
    FakeTcpServer::sendAll(fd, http(status, body));
  }

  UpnpOptions options() const {
    UpnpOptions o;
    o.ssdp.destination = Endpoint{Ipv4{0x7F000001u}, udp.port()};
    o.ssdp.listenMs = 400;
    o.http.connectTimeoutMs = 1000;
    o.http.totalTimeoutMs = 2000;
    o.maxEntries = 20;
    return o;
  }
};

UpnpReport run(FakeRouter& r) { return inspectUpnp(posixPlatform(), r.options()); }

bool hasFinding(const UpnpReport& r, const std::string& id) {
  for (const auto& f : r.findings)
    if (f.id == id) return true;
  return false;
}

}  // namespace

// ---- XML ----------------------------------------------------------------------------------------

TEST(Xml, ParsesElementsTextEntitiesAndCdata) {
  auto d = parseXml("<?xml version=\"1.0\"?><!-- hi --><a:root xmlns:a=\"x\" b='1'><c>1 &lt; 2 &amp; &#65;&#x42;</c>"
                    "<c><![CDATA[<raw>]]></c><e/></a:root>");
  ASSERT_TRUE(d.ok()) << xmlErrorId(d.error);
  EXPECT_EQ(d.root.name, "root");
  ASSERT_EQ(d.root.children.size(), 3u);
  EXPECT_EQ(d.root.children[0].text, "1 < 2 & AB");
  EXPECT_EQ(d.root.children[1].text, "<raw>");
  std::vector<const XmlNode*> cs;
  d.root.findAll("c", cs);
  EXPECT_EQ(cs.size(), 2u);
}

TEST(Xml, RefusesDoctypesAndUnknownEntities) {
  // The classic external entity and "billion laughs" shapes never get anywhere.
  EXPECT_EQ(parseXml("<!DOCTYPE r [<!ENTITY x SYSTEM \"file:///etc/passwd\">]><r>&x;</r>").error, XmlError::Doctype);
  EXPECT_EQ(parseXml("<!DOCTYPE r [<!ENTITY a \"aaaa\"><!ENTITY b \"&a;&a;\">]><r>&b;</r>").error, XmlError::Doctype);
  EXPECT_EQ(parseXml("<r>&x;</r>").error, XmlError::Entity);
  EXPECT_EQ(parseXml("<r>&#0;</r>").error, XmlError::Entity);
  EXPECT_EQ(parseXml("<r>&#x110000;</r>").error, XmlError::Entity);
  EXPECT_EQ(parseXml("<r a=\"&nope;\"/>").error, XmlError::Entity);
}

TEST(Xml, LimitsAndMalformedInput) {
  std::string deep;
  for (int i = 0; i < 40; ++i) deep += "<a>";
  for (int i = 0; i < 40; ++i) deep += "</a>";
  EXPECT_EQ(parseXml(deep).error, XmlError::TooDeep);
  XmlLimits small;
  small.maxBytes = 10;
  EXPECT_EQ(parseXml("<r>0123456789</r>", small).error, XmlError::TooLarge);
  std::string many = "<r>";
  for (int i = 0; i < 3000; ++i) many += "<x/>";
  many += "</r>";
  EXPECT_EQ(parseXml(many).error, XmlError::TooManyNodes);
  for (const char* bad : {"", "text", "<r>", "<r></s>", "<r/><r/>", "<r a=1/>", "<r>x</r>junk", "<>", "</r>", "<r><!-- x</r>",
                          "<r><![CDATA[x</r>", "<r a=\"<\"/>"})
    EXPECT_EQ(parseXml(bad).error, XmlError::Malformed) << bad;
  XmlLimits textCap;
  textCap.maxTextBytes = 4;
  auto d = parseXml("<r>abcdefgh</r>", textCap);
  ASSERT_TRUE(d.ok());
  EXPECT_EQ(d.root.text, "abcd");
}

// ---- URLs and pure parsing ----------------------------------------------------------------------

TEST(Upnp, UrlsStayOnIpv4LiteralsAndResolveRelativePaths) {
  auto u = parseHttpUrl("http://192.0.2.1:49152/rootDesc.xml");
  ASSERT_TRUE(u);
  EXPECT_EQ(u->port, 49152);
  EXPECT_EQ(u->path, "/rootDesc.xml");
  EXPECT_FALSE(parseHttpUrl("https://192.0.2.1/x"));
  EXPECT_FALSE(parseHttpUrl("http://router.lan/x"));         // names would need DNS
  EXPECT_FALSE(parseHttpUrl("http://user@192.0.2.1/x"));
  EXPECT_FALSE(parseHttpUrl("http://192.0.2.1/a b"));
  auto c = resolveUrl(*u, "ctl/IPConn");
  ASSERT_TRUE(c);
  EXPECT_EQ(c->path, "/ctl/IPConn");
  EXPECT_EQ(resolveUrl(*u, "/x")->path, "/x");
  EXPECT_EQ(resolveUrl(*u, "http://198.51.100.7/x")->address, *Ipv4::parse("198.51.100.7"));  // caller checks the host
  EXPECT_FALSE(resolveUrl(*u, "//198.51.100.7/x"));
  EXPECT_FALSE(resolveUrl(*u, "file:///etc/passwd"));
}

TEST(Upnp, DescriptionAndSoapParsing) {
  auto d = parseUpnpDescription(kDescription);
  ASSERT_TRUE(d);
  EXPECT_TRUE(d->hasWanService);
  EXPECT_EQ(d->controlUrl, "/ctl/IPConn");
  EXPECT_EQ(d->friendlyName, "Test Router & Co");
  EXPECT_EQ(d->model, "Faina Tests FR-1");
  auto e = parsePortMappingResponse(entry(8080, "TCP", "192.0.2.20", 80, "web cam", 3600));
  ASSERT_TRUE(e.ok);
  EXPECT_EQ(e.mapping.externalPort, 8080);
  EXPECT_EQ(e.mapping.internalClient, "192.0.2.20");
  EXPECT_EQ(e.mapping.leaseSeconds, 3600u);
  EXPECT_EQ(parsePortMappingResponse(fault(713)).faultCode, 713);
  EXPECT_TRUE(parsePortMappingResponse("<nope").malformed);
  EXPECT_TRUE(parsePortMappingResponse(entry(70000, "TCP", "x", 80, "")).malformed);
}

// ---- against the fake router --------------------------------------------------------------------

TEST(Upnp, ListsMappingsUntilTheEnd) {
  FakeRouter r(kDescription, [](int i) -> std::pair<int, std::string> {
    if (i == 0) return {200, entry(8080, "TCP", "192.0.2.20", 80, "camera")};
    if (i == 1) return {200, entry(3389, "TCP", "192.0.2.21", 3389, "&lt;script&gt;x&lt;/script&gt;", 0)};
    return {500, fault(713)};
  });
  UpnpReport rep = run(r);
  EXPECT_EQ(rep.status, UpnpStatus::Listed) << rep.detail.id;
  ASSERT_EQ(rep.mappings.size(), 2u);
  EXPECT_FALSE(rep.truncated);
  EXPECT_EQ(rep.mappings[1].description, "<script>x</script>");  // text, escaped wherever it is shown
  EXPECT_TRUE(hasFinding(rep, "upnp_mappings_readable"));
  EXPECT_TRUE(hasFinding(rep, "upnp_mapping"));
  EXPECT_TRUE(hasFinding(rep, "upnp_mapping_sensitive"));  // remote desktop forwarded
}

TEST(Upnp, EmptyListIsListedNotAnError) {
  FakeRouter r(kDescription, [](int) -> std::pair<int, std::string> { return {500, fault(713)}; });
  UpnpReport rep = run(r);
  EXPECT_EQ(rep.status, UpnpStatus::Listed);
  EXPECT_TRUE(rep.mappings.empty());
  EXPECT_TRUE(hasFinding(rep, "upnp_mappings_readable"));
}

TEST(Upnp, RefusalIsRefusedNotEmpty) {
  FakeRouter r(kDescription, [](int) -> std::pair<int, std::string> { return {500, fault(606)}; });
  UpnpReport rep = run(r);
  EXPECT_EQ(rep.status, UpnpStatus::Refused);
  EXPECT_EQ(rep.detail.id, "note.upnp_refused");
  EXPECT_TRUE(rep.findings.empty());
}

TEST(Upnp, NoListingActionIsNotSupported) {
  FakeRouter r(kDescription, [](int) -> std::pair<int, std::string> { return {500, fault(401)}; });
  EXPECT_EQ(run(r).status, UpnpStatus::NotSupported);
  std::string noWan = std::regex_replace(std::string(kDescription), std::regex("WANIPConnection"), "Layer3Forwarding");
  FakeRouter r2(noWan, [](int) -> std::pair<int, std::string> { return {500, fault(713)}; });
  UpnpReport rep = run(r2);
  EXPECT_EQ(rep.status, UpnpStatus::NotSupported);
  EXPECT_EQ(rep.detail.id, "note.upnp_no_wan_service");
}

TEST(Upnp, MalformedXmlFailsClearly) {
  FakeRouter r("<root><device>", [](int) -> std::pair<int, std::string> { return {500, fault(713)}; });
  UpnpReport rep = run(r);
  EXPECT_EQ(rep.status, UpnpStatus::Failed);
  EXPECT_EQ(rep.detail.id, "error.upnp_xml");
  FakeRouter withEntity(std::string("<!DOCTYPE root [<!ENTITY x SYSTEM \"http://198.51.100.1/\">]>") + kDescription,
                        [](int) -> std::pair<int, std::string> { return {500, fault(713)}; });
  rep = run(withEntity);
  EXPECT_EQ(rep.status, UpnpStatus::Failed);
  EXPECT_EQ(paramValue(rep.detail.params, "reason"), "doctype");
  FakeRouter badSoap(kDescription, [](int) -> std::pair<int, std::string> { return {200, "<s:Envelope><oops"}; });
  rep = run(badSoap);
  EXPECT_EQ(rep.status, UpnpStatus::Failed);
  EXPECT_EQ(rep.detail.id, "error.upnp_soap");
}

TEST(Upnp, EndlessListStopsAtTheLimit) {
  FakeRouter r(kDescription, [](int i) -> std::pair<int, std::string> {
    return {200, entry(10000 + i, "UDP", "192.0.2.30", 10000 + i, "endless")};
  });
  UpnpReport rep = run(r);
  EXPECT_EQ(rep.status, UpnpStatus::Listed);
  EXPECT_TRUE(rep.truncated);
  EXPECT_EQ(rep.mappings.size(), 20u);
  EXPECT_EQ(rep.detail.id, "note.upnp_truncated");
  // A router that repeats the same entry for every index is stopped early.
  FakeRouter same(kDescription, [](int) -> std::pair<int, std::string> { return {200, entry(9, "TCP", "192.0.2.30", 9, "")}; });
  rep = run(same);
  EXPECT_TRUE(rep.truncated);
  EXPECT_EQ(rep.mappings.size(), 1u);
  EXPECT_EQ(rep.detail.id, "note.upnp_repeating");
}

TEST(Upnp, DescriptionOnAnotherHostIsNeverFetched) {
  FakeRouter r(kDescription, [](int) -> std::pair<int, std::string> { return {500, fault(713)}; });
  r.locationHost = "198.51.100.9";  // the SSDP answer came from 127.0.0.1
  UpnpReport rep = run(r);
  EXPECT_EQ(rep.status, UpnpStatus::Failed);
  EXPECT_EQ(rep.detail.id, "error.upnp_other_host");
  EXPECT_EQ(r.requests.load(), 0);
  // A control URL on another host is refused too.
  std::string elsewhere = std::regex_replace(std::string(kDescription), std::regex("/ctl/IPConn"), "http://198.51.100.9/ctl");
  FakeRouter r2(elsewhere, [](int) -> std::pair<int, std::string> { return {500, fault(713)}; });
  rep = run(r2);
  EXPECT_EQ(rep.status, UpnpStatus::Failed);
  EXPECT_EQ(rep.detail.id, "error.upnp_other_host");
  EXPECT_EQ(r2.requests.load(), 1);  // the description only
}

TEST(Upnp, NoGatewayAndWrongGateway) {
  UpnpOptions o;
  o.ssdp.destination = Endpoint{Ipv4{0x7F000001u}, test::closedPort()};
  o.ssdp.listenMs = 200;
  UpnpReport rep = inspectUpnp(posixPlatform(), o);
  EXPECT_EQ(rep.status, UpnpStatus::NoGateway);
  FakeRouter r(kDescription, [](int) -> std::pair<int, std::string> { return {500, fault(713)}; });
  UpnpOptions only = r.options();
  only.expectedGateway = *Ipv4::parse("192.0.2.1");  // answers from anyone else are ignored
  EXPECT_EQ(inspectUpnp(posixPlatform(), only).status, UpnpStatus::NoGateway);
}

TEST(Upnp, CancelStopsTheList) {
  CancelToken cancel;
  std::atomic<int> served{0};
  FakeRouter r(kDescription, [&](int i) -> std::pair<int, std::string> {
    if (++served == 3) cancel.cancel();
    return {200, entry(20000 + i, "TCP", "192.0.2.40", 1, "")};
  });
  UpnpReport rep = inspectUpnp(posixPlatform(), r.options(), &cancel);
  EXPECT_TRUE(rep.cancelled);
  EXPECT_LT(rep.mappings.size(), 20u);
}
