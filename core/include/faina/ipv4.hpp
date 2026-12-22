// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// IPv4 addresses, CIDR blocks, subnet calculator and target policy.
// Faina 0.1 is IPv4-only (see docs/decisions/0004-ipv4-only.md).

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "faina/message.hpp"

namespace faina {

struct Ipv4 {
  std::uint32_t value = 0;  // host byte order
  bool operator==(const Ipv4& o) const { return value == o.value; }
  bool operator!=(const Ipv4& o) const { return value != o.value; }
  bool operator<(const Ipv4& o) const { return value < o.value; }
  std::string str() const;
  static std::optional<Ipv4> parse(const std::string& s);  // strict dotted quad
};

struct Cidr {
  Ipv4 network;
  int prefix = 32;
  static std::optional<Cidr> parse(const std::string& s);  // "a.b.c.d/n" or "a.b.c.d" (=/32)
  static Cidr fromAddressMask(Ipv4 addr, Ipv4 mask);
  Ipv4 mask() const;
  Ipv4 broadcast() const;
  std::uint64_t size() const;  // number of addresses
  bool contains(Ipv4 a) const;
  std::string str() const;
  // Host addresses (excludes network/broadcast for prefixes <= 30).
  std::vector<Ipv4> hosts() const;
};

enum class AddressScope {
  Loopback,     // 127.0.0.0/8
  Private,      // RFC 1918
  LinkLocal,    // 169.254.0.0/16
  SharedCgnat,  // 100.64.0.0/10 (RFC 6598): belongs to the ISP, treated as not yours
  Public,
  Reserved,     // 0/8, multicast, 240/4, broadcast, documentation ranges
};

AddressScope classify(Ipv4 a);
const char* scopeId(AddressScope s);  // "loopback", "private", ...
// True for scopes that are considered part of the user's own local network.
bool isLocalScope(AddressScope s);

struct SubnetInfo {
  Cidr cidr;
  Ipv4 mask;
  Ipv4 wildcard;
  Ipv4 broadcast;
  std::optional<Ipv4> firstHost;
  std::optional<Ipv4> lastHost;
  std::uint64_t addresses = 0;
  std::uint64_t usableHosts = 0;
  AddressScope scope = AddressScope::Public;
};

// Subnet calculator. Accepts "a.b.c.d/n" or "a.b.c.d m.m.m.m"; host bits are allowed.
Result<SubnetInfo> subnetInfo(const std::string& input);

struct TargetPolicy {
  bool allowPublic = false;          // set only after explicit user authorization
  std::uint64_t maxAddresses = 1024; // network size limit
};

// Checks that every address in `target` may be scanned under `policy`.
// Errors: error.target_reserved, error.target_public_requires_authorization,
//         error.network_too_large{size,max}.
Result<bool> checkTarget(const Cidr& target, const TargetPolicy& policy);

}  // namespace faina
