// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/discovery.hpp"
#include "faina/upnp.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <map>

#include "faina/findings.hpp"
#include "faina/parsers.hpp"
#include "faina/text.hpp"
#include "sock.hpp"

namespace faina {

using detail::Fd;

namespace {

constexpr char kIcmpMagic[4] = {'F', 'N', 'A', '1'};
constexpr std::size_t kIcmpPayload = 16;

std::uint16_t inetChecksum(const std::uint8_t* d, std::size_t len) {
  std::uint32_t sum = 0;
  for (std::size_t i = 0; i + 1 < len; i += 2) sum += static_cast<std::uint32_t>((d[i] << 8) | d[i + 1]);
  if (len & 1) sum += static_cast<std::uint32_t>(d[len - 1] << 8);
  while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
  return static_cast<std::uint16_t>(~sum);
}

void putU32(std::uint8_t* p, std::uint32_t v) {
  p[0] = static_cast<std::uint8_t>(v >> 24);
  p[1] = static_cast<std::uint8_t>(v >> 16);
  p[2] = static_cast<std::uint8_t>(v >> 8);
  p[3] = static_cast<std::uint8_t>(v);
}

std::uint32_t getU32(const std::uint8_t* p) {
  return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
         (static_cast<std::uint32_t>(p[2]) << 8) | p[3];
}

// Waits up to `ms` for the socket to become readable.
bool waitReadable(int fd, int ms) {
  pollfd p{};
  p.fd = fd;
  p.events = POLLIN;
  return ::poll(&p, 1, ms) > 0 && (p.revents & POLLIN);
}

}  // namespace

Result<std::vector<PingResult>> pingSweep(Platform& platform, const std::vector<Ipv4>& targets,
                                          const PingOptions& options, const CancelToken* cancel,
                                          const ProgressFn& progress) {
  using R = Result<std::vector<PingResult>>;
  IcmpSocket s = platform.openIcmpSocket();
  if (s.mode == IcmpMode::Unavailable) return R::fail("error.icmp_unavailable", {{"errno", std::to_string(s.error)}});
  Fd fd(s.fd);

  std::uint8_t cookie[8];
  if (!platform.randomBytes(cookie, sizeof cookie)) return R::fail("error.random_unavailable");
  std::uint16_t ident = static_cast<std::uint16_t>((cookie[0] << 8) | cookie[1]);

  std::vector<std::uint64_t> sentAt(targets.size(), 0);
  std::vector<bool> answered(targets.size(), false);
  std::vector<PingResult> replies;

  auto drain = [&] {
    std::uint8_t buf[1500];
    while (true) {
      sockaddr_in from{};
      socklen_t flen = sizeof from;
      ssize_t n = ::recvfrom(fd.get(), buf, sizeof buf, 0, reinterpret_cast<sockaddr*>(&from), &flen);
      if (n <= 0) return;
      std::size_t off = 0;
      // Raw sockets (and macOS datagram sockets) deliver the IPv4 header too.
      if ((buf[0] >> 4) == 4 && n >= 20) off = static_cast<std::size_t>(buf[0] & 0x0F) * 4;
      if (static_cast<std::size_t>(n) < off + 8 + kIcmpPayload) continue;
      const std::uint8_t* icmp = buf + off;
      if (icmp[0] != 0 || icmp[1] != 0) continue;  // echo reply only
      const std::uint8_t* pl = icmp + 8;
      if (std::memcmp(pl, kIcmpMagic, 4) != 0 || std::memcmp(pl + 4, cookie, 8) != 0) continue;
      std::uint32_t idx = getU32(pl + 12);
      if (idx >= targets.size() || answered[idx]) continue;
      if (detail::fromSockaddr(from) != targets[idx]) continue;
      answered[idx] = true;
      replies.push_back({targets[idx], static_cast<int>(platform.monotonicMs() - sentAt[idx])});
    }
  };

  if (progress) progress("phase.icmp", 0, targets.size());
  for (std::size_t i = 0; i < targets.size(); ++i) {
    if (isCancelled(cancel)) break;
    std::uint8_t pkt[8 + kIcmpPayload] = {};
    pkt[0] = 8;  // echo request
    pkt[4] = static_cast<std::uint8_t>(ident >> 8);
    pkt[5] = static_cast<std::uint8_t>(ident);
    pkt[6] = static_cast<std::uint8_t>(((i + 1) >> 8) & 0xFF);
    pkt[7] = static_cast<std::uint8_t>((i + 1) & 0xFF);
    std::memcpy(pkt + 8, kIcmpMagic, 4);
    std::memcpy(pkt + 12, cookie, 8);
    putU32(pkt + 20, static_cast<std::uint32_t>(i));
    std::uint16_t ck = inetChecksum(pkt, sizeof pkt);
    pkt[2] = static_cast<std::uint8_t>(ck >> 8);
    pkt[3] = static_cast<std::uint8_t>(ck);
    sockaddr_in to = detail::toSockaddr(targets[i], 0);
    sentAt[i] = platform.monotonicMs();
    ::sendto(fd.get(), pkt, sizeof pkt, 0, reinterpret_cast<const sockaddr*>(&to), sizeof to);
    if (waitReadable(fd.get(), std::max(0, options.intervalMs))) drain();
    if (progress) progress("phase.icmp", i + 1, targets.size());
  }
  std::uint64_t end = platform.monotonicMs() + static_cast<std::uint64_t>(std::max(0, options.timeoutMs));
  while (!isCancelled(cancel) && replies.size() < targets.size()) {
    std::uint64_t now = platform.monotonicMs();
    if (now >= end) break;
    if (waitReadable(fd.get(), static_cast<int>(std::min<std::uint64_t>(end - now, 50)))) drain();
  }
  std::sort(replies.begin(), replies.end(), [](const PingResult& a, const PingResult& b) { return a.address < b.address; });
  return replies;
}

namespace {

// Sends one datagram and collects replies for `listenMs`.
template <class OnPacket>
void udpExchange(Platform& platform, const Endpoint& dest, const std::string& payload, int listenMs,
                 const CancelToken* cancel, UdpExchangeStats* stats, OnPacket onPacket) {
  UdpExchangeStats local;
  UdpExchangeStats& st = stats ? *stats : local;
  st = UdpExchangeStats{};
  Fd fd(::socket(AF_INET, SOCK_DGRAM, 0));
  if (!fd.valid() || !detail::setNonBlocking(fd.get())) {
    st.sendError = errno;
    return;
  }
  st.socketOk = true;
  unsigned char ttl = 255;  // RFC 6762 section 11; harmless for SSDP
  ::setsockopt(fd.get(), IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
  sockaddr_in to = detail::toSockaddr(dest.address, dest.port);
  if (::sendto(fd.get(), payload.data(), payload.size(), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to) < 0) {
    st.sendError = errno;
    return;
  }
  st.sent = true;
  std::uint64_t end = platform.monotonicMs() + static_cast<std::uint64_t>(std::max(0, listenMs));
  std::size_t packets = 0;
  while (!isCancelled(cancel) && packets < 512) {
    std::uint64_t now = platform.monotonicMs();
    if (now >= end) break;
    if (!waitReadable(fd.get(), static_cast<int>(std::min<std::uint64_t>(end - now, 50)))) continue;
    while (packets < 512) {
      std::uint8_t buf[9000];
      sockaddr_in from{};
      socklen_t flen = sizeof from;
      ssize_t n = ::recvfrom(fd.get(), buf, sizeof buf, 0, reinterpret_cast<sockaddr*>(&from), &flen);
      if (n <= 0) break;
      ++packets;
      st.packets = packets;
      onPacket(detail::fromSockaddr(from), buf, static_cast<std::size_t>(n));
    }
  }
}

DiscoveredHost& hostFor(std::map<std::uint32_t, DiscoveredHost>& m, Ipv4 a) {
  DiscoveredHost& h = m[a.value];
  h.address = a;
  return h;
}

std::vector<DiscoveredHost> values(std::map<std::uint32_t, DiscoveredHost>& m) {
  std::vector<DiscoveredHost> out;
  for (auto& kv : m) out.push_back(std::move(kv.second));
  return out;
}

// Apple devices name their hardware in the TXT "model" key of _airplay, _raop and
// _device-info ("MacBookAir10,1", "AppleTV6,2", "AudioAccessory5,1"): the only reliable
// way to tell a Mac that receives AirPlay from a TV or a speaker (#76). Asked only when
// a host announced AirPlay: one PTR query for the three types (the TXT records usually
// come with the answer), then one TXT query for the instances that came without.
void appleModels(Platform& platform, const MdnsOptions& options, std::map<std::uint32_t, DiscoveredHost>& hosts,
                 const CancelToken* cancel, UdpExchangeStats* stats) {
  static const std::vector<std::string> kTypes = {"_airplay._tcp.local", "_raop._tcp.local", "_device-info._tcp.local"};
  bool airplay = false;
  for (const auto& kv : hosts)
    for (const auto& sv : kv.second.services) airplay |= iequals(sv, kTypes[0]) || iequals(sv, kTypes[1]);
  if (!airplay) return;
  auto isAppleType = [](const std::string& name) {
    for (const auto& t : kTypes)
      if (name.size() > t.size() && iequals(std::string_view(name).substr(name.size() - t.size()), t)) return true;
    return iequals(name, kTypes[0]) || iequals(name, kTypes[1]) || iequals(name, kTypes[2]);
  };
  std::map<std::string, std::uint32_t> instances;  // instance name -> host that announced it
  auto collect = [&](Ipv4 from, const std::uint8_t* d, std::size_t n) {
    auto msg = parseDnsMessage(d, n);
    if (!msg || (msg->flags & 0x8000) == 0) return;
    auto it = hosts.find(from.value);
    if (it == hosts.end()) return;  // only hosts that answered the browse
    for (const auto& r : msg->records) {
      if (r.type == 12 && isAppleType(r.name) && instances.size() < 16) instances.emplace(r.target, from.value);
      if (r.type != 16 || !isAppleType(r.name) || !it->second.model.empty()) continue;
      for (const auto& t : r.txt) {
        auto e = parseTxtEntry(t);
        if (e && e->hasValue && iequals(e->key, "model") && !e->value.empty()) {
          it->second.model = sanitizeForDisplay(e->value, 64);
          break;
        }
      }
    }
  };
  udpExchange(platform, options.destination, buildMdnsQuery(kTypes, 12), options.listenMs, cancel, stats, collect);
  std::vector<std::string> missing;
  for (const auto& kv : instances)
    if (hosts[kv.second].model.empty() && missing.size() < 8) missing.push_back(kv.first);
  if (missing.empty() || isCancelled(cancel)) return;
  std::string q = buildMdnsQuery(missing, 16);
  if (!q.empty()) udpExchange(platform, options.destination, q, options.listenMs, cancel, stats, collect);
}

}  // namespace

std::vector<DiscoveredHost> mdnsBrowse(Platform& platform, const MdnsOptions& options, const CancelToken* cancel,
                                       UdpExchangeStats* stats) {
  std::map<std::uint32_t, DiscoveredHost> hosts;
  const std::string kServices = "_services._dns-sd._udp.local";
  std::string query = buildMdnsQuery(kServices, 12);
  udpExchange(platform, options.destination, query, options.listenMs, cancel, stats,
              [&](Ipv4 from, const std::uint8_t* d, std::size_t n) {
                auto msg = parseDnsMessage(d, n);
                if (!msg || (msg->flags & 0x8000) == 0) return;  // responses only
                DiscoveredHost& h = hostFor(hosts, from);
                h.methods.insert("mdns");
                for (const auto& r : msg->records) {
                  if (h.names.size() >= 32 || h.services.size() >= 32) break;
                  if (r.type == 12 && iequals(r.name, kServices)) h.services.insert(sanitizeForDisplay(r.target, 128));
                  else if (r.type == 12) h.names.insert(sanitizeForDisplay(r.target, 128));
                  else if (r.type == 1 || r.type == 33) h.names.insert(sanitizeForDisplay(r.type == 1 ? r.name : r.target, 128));
                }
              });
  if (!isCancelled(cancel)) appleModels(platform, options, hosts, cancel, stats);
  return values(hosts);
}

std::vector<DiscoveredHost> ssdpSearch(Platform& platform, const SsdpOptions& options, const CancelToken* cancel,
                                       UdpExchangeStats* stats) {
  std::map<std::uint32_t, DiscoveredHost> hosts;
  std::string req =
      "M-SEARCH * HTTP/1.1\r\n"
      "HOST: 239.255.255.250:1900\r\n"
      "MAN: \"ssdp:discover\"\r\n"
      "MX: 1\r\n"
      "ST: ssdp:all\r\n\r\n";
  udpExchange(platform, options.destination, req, options.listenMs, cancel, stats,
              [&](Ipv4 from, const std::uint8_t* d, std::size_t n) {
                auto head = parseHttpHead(std::string_view(reinterpret_cast<const char*>(d), n));
                if (!head || head->status != 200) return;
                DiscoveredHost& h = hostFor(hosts, from);
                h.methods.insert("ssdp");
                if (auto s = head->get("server"); s && h.ssdpServer.empty()) h.ssdpServer = sanitizeForDisplay(*s, 160);
                if (auto st = head->get("st"); st && h.ssdpType.empty()) h.ssdpType = sanitizeForDisplay(*st, 160);
              });
  return values(hosts);
}

std::vector<MdnsAnswer> mdnsQuery(Platform& platform, const MdnsOptions& options, const std::string& name, std::uint16_t type,
                                  const CancelToken* cancel) {
  std::vector<MdnsAnswer> out;
  std::string query = buildMdnsQuery(name, type);
  if (query.empty()) return out;
  udpExchange(platform, options.destination, query, options.listenMs, cancel, nullptr,
              [&](Ipv4 from, const std::uint8_t* d, std::size_t n) {
                if (out.size() >= 128) return;
                auto msg = parseDnsMessage(d, n);
                if (!msg || (msg->flags & 0x8000) == 0) return;  // responses only
                out.push_back({from, std::move(*msg)});
              });
  return out;
}

std::vector<SsdpResponse> ssdpQuery(Platform& platform, const SsdpOptions& options, const std::string& searchTarget,
                                    const CancelToken* cancel) {
  std::vector<SsdpResponse> out;
  std::string st;
  for (char c : searchTarget)
    if (c > 0x20 && c < 0x7F) st += c;  // nothing that could break the request
  std::string req =
      "M-SEARCH * HTTP/1.1\r\n"
      "HOST: 239.255.255.250:1900\r\n"
      "MAN: \"ssdp:discover\"\r\n"
      "MX: 1\r\n"
      "ST: " + st + "\r\n\r\n";
  udpExchange(platform, options.destination, req, options.listenMs, cancel, nullptr,
              [&](Ipv4 from, const std::uint8_t* d, std::size_t n) {
                if (out.size() >= 64) return;
                auto head = parseHttpHead(std::string_view(reinterpret_cast<const char*>(d), n));
                if (!head || head->status != 200) return;
                SsdpResponse r;
                r.from = from;
                r.st = sanitizeForDisplay(head->get("st").value_or(""), 200);
                r.usn = sanitizeForDisplay(head->get("usn").value_or(""), 200);
                r.server = sanitizeForDisplay(head->get("server").value_or(""), 160);
                // Kept raw (bounded) to be parsed as a URL; never shown before sanitizing.
                r.location = trim(head->get("location").value_or("")).substr(0, 512);
                out.push_back(std::move(r));
              });
  return out;
}

std::vector<Ipv4> tcpPing(Platform& platform, const std::vector<Ipv4>& targets, const std::vector<std::uint16_t>& ports,
                          int timeoutMs, const EngineOptions& engine, const CancelToken* cancel,
                          const ProgressFn& progress) {
  std::vector<Ipv4> remaining = targets, alive;
  std::size_t total = targets.size() * ports.size(), doneBefore = 0;
  for (std::uint16_t port : ports) {
    if (remaining.empty() || isCancelled(cancel)) break;
    std::vector<TcpTask> tasks;
    for (Ipv4 a : remaining) {
      TcpTask t;
      t.address = a;
      t.port = port;
      t.connectTimeoutMs = timeoutMs;
      tasks.push_back(std::move(t));
    }
    auto wrapped = [&](const char* phase, std::size_t d, std::size_t) {
      if (progress) progress(phase, doneBefore + d, total);
    };
    auto res = runTcpTasks(platform, tasks, engine, cancel, wrapped, "phase.tcp_ping");
    doneBefore += tasks.size();
    std::vector<Ipv4> still;
    for (std::size_t i = 0; i < res.size(); ++i) {
      if (res[i].state == TcpState::Open || res[i].state == TcpState::Refused) alive.push_back(remaining[i]);
      else still.push_back(remaining[i]);
    }
    remaining.swap(still);
  }
  std::sort(alive.begin(), alive.end());
  return alive;
}

DiscoveryReport discoverHosts(Platform& platform, const DiscoveryOptions& options, const CancelToken* cancel,
                              const ProgressFn& progress) {
  DiscoveryReport rep;
  rep.network = options.network;
  std::map<std::uint32_t, DiscoveredHost> hosts;
  std::vector<Ipv4> targets = options.network.hosts();

  auto merge = [&](const std::vector<DiscoveredHost>& found) {
    for (const auto& f : found) {
      if (!options.network.contains(f.address)) continue;  // answers from elsewhere are ignored
      DiscoveredHost& h = hostFor(hosts, f.address);
      h.methods.insert(f.methods.begin(), f.methods.end());
      h.names.insert(f.names.begin(), f.names.end());
      h.services.insert(f.services.begin(), f.services.end());
      if (h.ssdpServer.empty()) h.ssdpServer = f.ssdpServer;
      if (h.ssdpType.empty()) h.ssdpType = f.ssdpType;
      if (h.model.empty()) h.model = f.model;
    }
  };

  if (options.useIcmp && !isCancelled(cancel)) {
    auto pings = pingSweep(platform, targets, options.ping, cancel, progress);
    if (!pings) {
      rep.notes.push_back(pings.error());
    } else {
      for (const auto& p : *pings) {
        DiscoveredHost& h = hostFor(hosts, p.address);
        h.methods.insert("icmp");
        h.rttMs = p.rttMs;
      }
    }
  }
  if (options.useMdns && !isCancelled(cancel)) {
    if (progress) progress("phase.mdns", 0, 1);
    merge(mdnsBrowse(platform, options.mdns, cancel));
    if (progress) progress("phase.mdns", 1, 1);
  }
  if (options.useSsdp && !isCancelled(cancel)) {
    if (progress) progress("phase.ssdp", 0, 1);
    merge(ssdpSearch(platform, options.ssdp, cancel));
    if (progress) progress("phase.ssdp", 1, 1);
  }
  if (options.useTcp && !isCancelled(cancel)) {
    std::vector<Ipv4> rest;
    for (Ipv4 a : targets)
      if (!hosts.count(a.value)) rest.push_back(a);
    for (Ipv4 a : tcpPing(platform, rest, options.tcpPorts, options.tcpTimeoutMs, options.engine, cancel, progress))
      hostFor(hosts, a).methods.insert("tcp");
  }
  rep.cancelled = isCancelled(cancel);
  rep.hosts = values(hosts);
  for (const auto& h : rep.hosts) {
    std::string target = h.address.str();
    if (!h.ssdpServer.empty() || h.methods.count("ssdp"))
      rep.findings.push_back(makeFinding("upnp_present", {{"server", h.ssdpServer}}, target, h.ssdpType));
    if (!h.services.empty())
      rep.findings.push_back(makeFinding("mdns_services", {{"count", std::to_string(h.services.size())}}, target));
  }
  return rep;
}

std::optional<Cidr> defaultLocalNetwork(Platform& platform, std::uint64_t maxAddresses, std::vector<Message>* notes) {
  for (const auto& ni : platform.interfaces()) {
    AddressScope s = classify(ni.address);
    if (s != AddressScope::Private && s != AddressScope::LinkLocal) continue;
    Cidr c = Cidr::fromAddressMask(ni.address, ni.netmask);
    if (c.size() > maxAddresses) {
      Cidr narrowed = Cidr::fromAddressMask(ni.address, Ipv4{0xFFFFFF00u});
      if (notes)
        notes->push_back({"note.network_narrowed", {{"original", c.str()}, {"used", narrowed.str()}}});
      return narrowed;
    }
    return c;
  }
  return std::nullopt;
}

}  // namespace faina
