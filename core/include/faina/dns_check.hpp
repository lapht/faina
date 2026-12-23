// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Split-horizon DNS check (#27): ask the resolver the network gives and, only if the
// user chooses one, a second resolver the same names over plain DNS (UDP port 53), and
// compare answers, response codes and TTLs. Answers are parsed with the same DNS
// parser as mDNS (parseDnsMessage).
//
// A difference alone is information: load balancing, geographic answers and ad-blocking
// resolvers all give different answers on purpose. Three patterns are highlighted:
// internal names that a public resolver answers, public names that point to private
// addresses, and resolvers that answer for names that do not exist.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "faina/discovery.hpp"
#include "faina/ipv4.hpp"
#include "faina/message.hpp"
#include "faina/platform.hpp"

namespace faina {

struct DnsLookup {
  bool answered = false;  // a response for this question arrived from the resolver
  std::string error;      // error id when !answered
  int rcode = -1;         // 0 NOERROR, 2 SERVFAIL, 3 NXDOMAIN, 5 REFUSED, ...
  bool authoritative = false, recursionAvailable = false, truncated = false;
  std::vector<Ipv4> addresses;     // A records of the answer section, sorted
  std::vector<std::string> cnames; // CNAME targets met on the way (sanitized)
  std::uint32_t ttl = 0;           // smallest TTL of the A answers
  int rttMs = -1;
  bool sameAnswer(const DnsLookup& o) const { return rcode == o.rcode && addresses == o.addresses; }
};

// One A query over UDP. Only a response from the resolver's address and port, with
// the query's random id and the same question, is accepted. One retry.
DnsLookup lookupA(Platform& platform, const Endpoint& resolver, const std::string& name, int timeoutMs,
                  const CancelToken* cancel = nullptr);

enum class NameKind { Internal, Public };
// Internal: a single label, or a name under home.arpa (RFC 8375) or a suffix commonly
// used inside home networks (lan, local, internal, intranet, corp, home, localdomain).
NameKind nameKind(const std::string& name);
// A name that can be sent: letters, digits, '-', '_' and dots, labels of 1-63 bytes.
bool validDnsName(const std::string& name);

struct DnsNameResult {
  std::string name;
  NameKind kind = NameKind::Public;
  DnsLookup local;
  std::optional<DnsLookup> other;
  bool differs = false;
  std::vector<Message> notes;  // likely legitimate reasons for a difference
};

struct DnsCheckOptions {
  Endpoint local;                 // the network's resolver
  std::optional<Endpoint> other;  // only when the user chose one, and confirmed
  std::vector<std::string> names;
  bool probeNonexistent = true;   // a random name that cannot exist
  std::string probeSuffix = "example.com";  // RFC 2606: no wildcard, so random labels do not exist
  int timeoutMs = 2000;
};

struct DnsCheckReport {
  Endpoint local;
  std::optional<Endpoint> other;
  std::vector<DnsNameResult> names;
  std::optional<DnsNameResult> probe;  // the nonexistent name
  std::vector<Finding> findings;
  bool cancelled = false;
};

DnsCheckReport checkDns(Platform& platform, const DnsCheckOptions& options, const CancelToken* cancel = nullptr,
                        const ProgressFn& progress = {});

// Pure evaluation (unit-tested): findings and notes from the lookups.
void evaluateDns(DnsCheckReport& report);

}  // namespace faina
