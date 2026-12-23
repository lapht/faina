// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Host discovery on the local network: ICMP echo, TCP probes (a refusal also
// proves a host exists), mDNS and SSDP. No raw sockets beyond ICMP echo, so
// everything works with the Switch bsd:u service.

#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "faina/engine.hpp"
#include "faina/ipv4.hpp"
#include "faina/message.hpp"
#include "faina/parsers.hpp"
#include "faina/platform.hpp"

namespace faina {

struct Endpoint {
  Ipv4 address;
  std::uint16_t port = 0;
};

struct DiscoveredHost {
  Ipv4 address;
  std::set<std::string> methods;   // "icmp", "tcp", "mdns", "ssdp"
  std::set<std::string> names;     // mDNS host/instance names (sanitized)
  std::set<std::string> services;  // mDNS service types, e.g. "_ipp._tcp.local" (sanitized)
  std::string ssdpServer;          // SSDP SERVER header (sanitized)
  std::string ssdpType;            // SSDP ST header (sanitized)
  std::string model;               // mDNS TXT "model" of AirPlay/_device-info, e.g. "MacBookAir10,1" (sanitized)
  int rttMs = -1;                  // ICMP round trip, if any
};

struct PingResult {
  Ipv4 address;
  int rttMs = 0;
};

struct PingOptions {
  int timeoutMs = 1000;   // wait after the last echo request
  int intervalMs = 5;     // pause between echo requests
};

// Returns the hosts that answered, or an error if ICMP is unavailable
// (error.icmp_unavailable{errno}).
Result<std::vector<PingResult>> pingSweep(Platform& platform, const std::vector<Ipv4>& targets,
                                          const PingOptions& options, const CancelToken* cancel = nullptr,
                                          const ProgressFn& progress = {});

// What happened on the wire during an mDNS or SSDP exchange (app diagnostics).
struct UdpExchangeStats {
  bool socketOk = false;
  bool sent = false;
  int sendError = 0;        // errno of a failed socket() or sendto()
  std::size_t packets = 0;  // datagrams received, valid or not
};

struct MdnsOptions {
  Endpoint destination{Ipv4{0xE00000FBu}, 5353};  // 224.0.0.251:5353
  int listenMs = 2000;
};
std::vector<DiscoveredHost> mdnsBrowse(Platform& platform, const MdnsOptions& options,
                                       const CancelToken* cancel = nullptr, UdpExchangeStats* stats = nullptr);

struct SsdpOptions {
  Endpoint destination{Ipv4{0xEFFFFFFAu}, 1900};  // 239.255.255.250:1900
  int listenMs = 2000;
};
std::vector<DiscoveredHost> ssdpSearch(Platform& platform, const SsdpOptions& options,
                                       const CancelToken* cancel = nullptr, UdpExchangeStats* stats = nullptr);

// One mDNS question (QU bit set) and every response collected for listenMs: the
// sender and the parsed message (responses only). Used by the privacy inspector (#28)
// to follow service types to instances and their SRV/TXT records.
struct MdnsAnswer {
  Ipv4 from;
  DnsMessage message;
};
std::vector<MdnsAnswer> mdnsQuery(Platform& platform, const MdnsOptions& options, const std::string& name, std::uint16_t type,
                                  const CancelToken* cancel = nullptr);

// TCP "ping": connection attempts to a few common ports. Open or refused
// means the host is up.
std::vector<Ipv4> tcpPing(Platform& platform, const std::vector<Ipv4>& targets, const std::vector<std::uint16_t>& ports,
                          int timeoutMs, const EngineOptions& engine, const CancelToken* cancel = nullptr,
                          const ProgressFn& progress = {});

struct DiscoveryOptions {
  Cidr network;
  bool useIcmp = true;
  bool useTcp = true;
  bool useMdns = true;
  bool useSsdp = true;
  std::vector<std::uint16_t> tcpPorts{80, 443, 22, 445, 8080};
  int tcpTimeoutMs = 700;
  EngineOptions engine{32, 5};
  PingOptions ping;
  MdnsOptions mdns;
  SsdpOptions ssdp;
};

struct DiscoveryReport {
  Cidr network;
  std::vector<DiscoveredHost> hosts;  // sorted by address
  std::vector<Message> notes;         // e.g. note.icmp_unavailable
  std::vector<Finding> findings;
  bool cancelled = false;
};

DiscoveryReport discoverHosts(Platform& platform, const DiscoveryOptions& options, const CancelToken* cancel = nullptr,
                              const ProgressFn& progress = {});

// The local network to use by default: the first private interface. Networks
// larger than maxAddresses are narrowed to the /24 around the interface
// address (note.network_narrowed).
std::optional<Cidr> defaultLocalNetwork(Platform& platform, std::uint64_t maxAddresses, std::vector<Message>* notes);

}  // namespace faina
