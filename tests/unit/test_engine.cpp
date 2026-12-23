// SPDX-License-Identifier: GPL-3.0-or-later
// Engine, port scan, identification and discovery against loopback fakes.
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>

#include "fake_server.hpp"
#include "faina/discovery.hpp"
#include "faina/engine.hpp"
#include "faina/parsers.hpp"
#include "faina/scan.hpp"

using namespace faina;
using test::FakeTcpServer;

namespace {
const Ipv4 kLoop{0x7F000001u};
Platform& P() { return posixPlatform(); }
}  // namespace

TEST(Engine, OpenClosedAndBanner) {
  FakeTcpServer banner([](int fd) { FakeTcpServer::sendAll(fd, "HELLO\r\n"); });
  std::uint16_t closed = test::closedPort();
  std::vector<TcpTask> tasks(3);
  tasks[0].address = tasks[1].address = tasks[2].address = kLoop;
  tasks[0].port = banner.port();
  tasks[1].port = closed;
  tasks[2].port = banner.port();
  tasks[2].maxRead = 100;
  auto res = runTcpTasks(P(), tasks, EngineOptions{4, 0});
  ASSERT_EQ(res.size(), 3u);
  EXPECT_EQ(res[0].state, TcpState::Open);
  EXPECT_EQ(res[1].state, TcpState::Refused);
  EXPECT_EQ(res[2].state, TcpState::Open);
  EXPECT_EQ(res[2].data, "HELLO\r\n");
  EXPECT_TRUE(res[2].peerClosed);
}

TEST(Engine, SendsPayloadAndStopsAtLimitOrPredicate) {
  FakeTcpServer echo([](int fd) {
    std::string in = FakeTcpServer::readSome(fd, 2000, 4);
    FakeTcpServer::sendAll(fd, "got:" + in + std::string(10000, 'x'));
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
  });
  TcpTask t;
  t.address = kLoop;
  t.port = echo.port();
  t.payload = "ping";
  t.maxRead = 64;
  auto r = runTcpTasks(P(), {t}, EngineOptions{1, 0});
  EXPECT_EQ(r[0].data.substr(0, 8), "got:ping");
  EXPECT_TRUE(r[0].truncated);
  EXPECT_EQ(r[0].data.size(), 64u);
  t.maxRead = 100000;
  t.complete = [](const std::string& d) { return d.size() >= 8; };
  r = runTcpTasks(P(), {t}, EngineOptions{1, 0});
  EXPECT_FALSE(r[0].truncated);
  EXPECT_GE(r[0].data.size(), 8u);
}

TEST(Engine, ReadTimeoutKeepsPartialData) {
  FakeTcpServer slow([](int fd) {
    FakeTcpServer::sendAll(fd, "partial");
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
  });
  TcpTask t;
  t.address = kLoop;
  t.port = slow.port();
  t.maxRead = 1000;
  t.readTimeoutMs = 300;
  auto start = std::chrono::steady_clock::now();
  auto r = runTcpTasks(P(), {t}, EngineOptions{1, 0});
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
  EXPECT_EQ(r[0].state, TcpState::Open);
  EXPECT_EQ(r[0].data, "partial");
  EXPECT_FALSE(r[0].peerClosed);
  EXPECT_LT(ms, 1200);
}

TEST(Engine, RespectsInFlightLimitAndReportsProgress) {
  FakeTcpServer hold([](int fd) {
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    FakeTcpServer::sendAll(fd, "x");
  });
  std::vector<TcpTask> tasks(9);
  for (auto& t : tasks) {
    t.address = kLoop;
    t.port = hold.port();
    t.maxRead = 1;
  }
  std::size_t last = 0, total = 0;
  auto res = runTcpTasks(P(), tasks, EngineOptions{3, 0}, nullptr, [&](const char*, std::size_t d, std::size_t t) {
    last = d;
    total = t;
  });
  for (auto& r : res) EXPECT_EQ(r.state, TcpState::Open);
  EXPECT_LE(hold.maxConcurrent(), 3);
  EXPECT_EQ(last, 9u);
  EXPECT_EQ(total, 9u);
}

TEST(Engine, Cancels) {
  FakeTcpServer hold([](int) { std::this_thread::sleep_for(std::chrono::milliseconds(500)); });
  std::vector<TcpTask> tasks(20);
  for (auto& t : tasks) {
    t.address = kLoop;
    t.port = hold.port();
    t.maxRead = 1;
    t.readTimeoutMs = 2000;
  }
  CancelToken cancel;
  std::thread killer([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    cancel.cancel();
  });
  auto start = std::chrono::steady_clock::now();
  auto res = runTcpTasks(P(), tasks, EngineOptions{2, 0}, &cancel);
  killer.join();
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
  EXPECT_LT(ms, 1000);
  EXPECT_EQ(res.back().state, TcpState::Cancelled);
}

TEST(PortList, Parses) {
  auto p = parsePortList("80, 22,8000-8002,22");
  ASSERT_TRUE(p);
  EXPECT_EQ(*p, (std::vector<std::uint16_t>{22, 80, 8000, 8001, 8002}));
  for (const char* bad : {"", "0", "65536", "a", "10-5", "1,,2", "1-", "-1"}) EXPECT_FALSE(parsePortList(bad)) << bad;
  EXPECT_EQ(parsePortList("1-1000", 100).error().id, "error.too_many_ports");
  EXPECT_FALSE(quickPorts().empty());
  EXPECT_TRUE(std::is_sorted(quickPorts().begin(), quickPorts().end()));
}

TEST(Identify, BannerHttpAndPortFallback) {
  auto db = SignatureDb::loadDirectory(std::string(FAINA_SOURCE_DIR) + "/data/signatures");
  ASSERT_TRUE(db);
  FakeTcpServer ssh([](int fd) { FakeTcpServer::sendAll(fd, "SSH-2.0-OpenSSH_9.6p1\r\n"); });
  FakeTcpServer telnet([](int fd) { FakeTcpServer::sendAll(fd, std::string("\xff\xfd\x18", 3)); });
  FakeTcpServer http([](int fd) {
    FakeTcpServer::readSome(fd, 2000, 16);
    FakeTcpServer::sendAll(fd, "HTTP/1.1 200 OK\r\nServer: nginx/1.18.0\r\nContent-Length: 0\r\n\r\n");
  });
  FakeTcpServer silent([](int fd) { FakeTcpServer::readSome(fd, 4000, 100000); });
  std::vector<PortResult> open = {{kLoop, ssh.port(), TcpState::Open, 0},
                                  {kLoop, telnet.port(), TcpState::Open, 0},
                                  {kLoop, http.port(), TcpState::Open, 0},
                                  {kLoop, silent.port(), TcpState::Open, 0}};
  IdentifyOptions o;
  o.bannerWaitMs = 400;
  o.probeTimeoutMs = 500;
  auto s = identifyServices(P(), open, *db, o);
  ASSERT_EQ(s.size(), 4u);
  EXPECT_EQ(s[0].service, "ssh");
  EXPECT_EQ(s[0].version, "9.6p1");
  EXPECT_EQ(s[0].confidence, Confidence::High);
  EXPECT_EQ(s[0].evidence.at(0).probe, "banner");
  EXPECT_EQ(s[1].service, "telnet");
  EXPECT_EQ(s[1].evidence.at(0).excerpt, "\\xff\\xfd\\x18");
  EXPECT_EQ(s[2].service, "http");
  EXPECT_EQ(s[2].product, "nginx");
  EXPECT_EQ(s[3].service, "unknown");
  auto f = serviceFindings(s);
  bool telnetFinding = false, versionFinding = false, unknownFinding = false;
  for (auto& x : f) {
    telnetFinding |= x.id == "telnet_open";
    versionFinding |= x.id == "version_disclosed";
    unknownFinding |= x.id == "unknown_service";
  }
  EXPECT_TRUE(telnetFinding);
  EXPECT_TRUE(versionFinding);
  EXPECT_TRUE(unknownFinding);
}

TEST(Discovery, TcpPingCountsRefusalAsAlive) {
  std::uint16_t closed = test::closedPort();
  auto alive = tcpPing(P(), {kLoop}, {closed}, 500, EngineOptions{4, 0});
  ASSERT_EQ(alive.size(), 1u);
  EXPECT_EQ(alive[0], kLoop);
}

namespace {
std::string dnsName(const std::string& n) {
  std::string out;
  std::size_t start = 0;
  while (start < n.size()) {
    std::size_t dot = n.find('.', start);
    if (dot == std::string::npos) dot = n.size();
    out += static_cast<char>(dot - start);
    out += n.substr(start, dot - start);
    start = dot + 1;
  }
  return out + std::string(1, '\0');
}
std::string rr(const std::string& name, std::uint16_t type, const std::string& rdata) {
  std::string r = dnsName(name);
  r += static_cast<char>(type >> 8);
  r += static_cast<char>(type & 0xFF);
  r += std::string("\x00\x01\x00\x00\x00\x78", 6);
  r += static_cast<char>(rdata.size() >> 8);
  r += static_cast<char>(rdata.size() & 0xFF);
  return r + rdata;
}
std::string response(const std::vector<std::string>& answers) {
  std::string h("\x00\x00\x84\x00\x00\x00\x00", 7);
  h += static_cast<char>(answers.size());
  h += std::string("\x00\x00\x00\x00", 4);
  for (const auto& a : answers) h += a;
  return h;
}
std::string txt(const std::vector<std::string>& entries) {
  std::string d;
  for (const auto& e : entries) d += static_cast<char>(e.size()) + e;
  return d;
}
}  // namespace

// #76: the TXT "model" of an AirPlay receiver, with the PTR answer or asked for afterwards.
TEST(Discovery, MdnsReadsTheAppleModel) {
  for (bool txtWithPtr : {true, false}) {
    std::atomic<int> txtQueries{0};
    test::FakeUdpServer mdns([&](const std::string& q) {
      if (q.size() < 12) return std::string();
      if (q.find("_services") != std::string::npos)
        return response({rr("_services._dns-sd._udp.local", 12, dnsName("_airplay._tcp.local")),
                         rr("_services._dns-sd._udp.local", 12, dnsName("_raop._tcp.local"))});
      std::string inst = "Laptop._airplay._tcp.local";
      std::string record = rr(inst, 16, txt({"deviceid=00:00:5E:00:53:01", "model=MacBookAir10,1", "srcvers=1"}));
      if (q.size() > 17 && static_cast<unsigned char>(q[q.size() - 3]) == 16) {  // a TXT question
        ++txtQueries;
        return response({record});
      }
      if (txtWithPtr) return response({rr("_airplay._tcp.local", 12, dnsName(inst)), record});
      return response({rr("_airplay._tcp.local", 12, dnsName(inst))});
    });
    MdnsOptions mo;
    mo.destination = {kLoop, mdns.port()};
    mo.listenMs = 300;
    auto m = mdnsBrowse(P(), mo);
    ASSERT_EQ(m.size(), 1u);
    EXPECT_EQ(m[0].model, "MacBookAir10,1") << txtWithPtr;
    EXPECT_EQ(txtQueries.load(), txtWithPtr ? 0 : 1);
  }
}

// No AirPlay announced: no extra query.
TEST(Discovery, MdnsAsksForModelsOnlyWithAirPlay) {
  std::atomic<int> queries{0};
  test::FakeUdpServer mdns([&](const std::string& q) {
    ++queries;
    if (q.size() < 12) return std::string();
    return response({rr("_services._dns-sd._udp.local", 12, dnsName("_ipp._tcp.local"))});
  });
  MdnsOptions mo;
  mo.destination = {kLoop, mdns.port()};
  mo.listenMs = 300;
  auto m = mdnsBrowse(P(), mo);
  ASSERT_EQ(m.size(), 1u);
  EXPECT_TRUE(m[0].model.empty());
  EXPECT_EQ(queries.load(), 1);
}

TEST(Discovery, MdnsAndSsdpAgainstLoopbackResponders) {
  test::FakeUdpServer mdns([](const std::string& q) {
    if (q.size() < 12) return std::string();
    // Answer: PTR _services._dns-sd._udp.local -> _ipp._tcp.local
    std::string r("\x00\x00\x84\x00\x00\x00\x00\x01\x00\x00\x00\x00", 12);
    r += std::string("\x09_services\x07_dns-sd\x04_udp\x05local\x00", 30);
    r += std::string("\x00\x0c\x00\x01\x00\x00\x00\x78\x00\x11", 10);
    r += std::string("\x04_ipp\x04_tcp\x05local\x00", 17);
    return r;
  });
  test::FakeUdpServer ssdp([](const std::string& q) {
    if (q.rfind("M-SEARCH", 0) != 0) return std::string();
    return std::string("HTTP/1.1 200 OK\r\nST: upnp:rootdevice\r\nSERVER: FakeOS/1.0 UPnP/1.1 Faina-Test/0.1\r\n\r\n");
  });
  MdnsOptions mo;
  mo.destination = {kLoop, mdns.port()};
  mo.listenMs = 400;
  auto m = mdnsBrowse(P(), mo);
  ASSERT_EQ(m.size(), 1u);
  EXPECT_TRUE(m[0].services.count("_ipp._tcp.local"));
  SsdpOptions so;
  so.destination = {kLoop, ssdp.port()};
  so.listenMs = 400;
  auto s = ssdpSearch(P(), so);
  ASSERT_EQ(s.size(), 1u);
  EXPECT_EQ(s[0].ssdpType, "upnp:rootdevice");

  DiscoveryOptions d;
  d.network = *Cidr::parse("127.0.0.1/32");
  d.useIcmp = false;
  d.mdns = mo;
  d.ssdp = so;
  d.tcpPorts = {test::closedPort()};
  auto rep = discoverHosts(P(), d);
  ASSERT_EQ(rep.hosts.size(), 1u);
  EXPECT_TRUE(rep.hosts[0].methods.count("mdns"));
  EXPECT_TRUE(rep.hosts[0].methods.count("ssdp"));
  EXPECT_FALSE(rep.findings.empty());
}

TEST(Discovery, PingLoopbackWhenAvailable) {
  auto r = pingSweep(P(), {kLoop}, PingOptions{1000, 0});
  if (!r) {
    // The error must be the documented one; CI enables unprivileged ping so this branch is exercised only locally.
    EXPECT_EQ(r.error().id, "error.icmp_unavailable");
    if (std::getenv("FAINA_EXPECT_ICMP")) ADD_FAILURE() << "ICMP expected to be available";
    return;
  }
  ASSERT_EQ(r->size(), 1u);
  EXPECT_EQ((*r)[0].address, kLoop);
}
