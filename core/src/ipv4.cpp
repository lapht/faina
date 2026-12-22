// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/ipv4.hpp"

#include <cctype>

namespace faina {

std::string paramValue(const Params& params, const std::string& key) {
  for (const auto& kv : params)
    if (kv.first == key) return kv.second;
  return {};
}

const char* severityId(Severity s) {
  switch (s) {
    case Severity::Info: return "info";
    case Severity::Low: return "low";
    case Severity::Medium: return "medium";
    case Severity::High: return "high";
  }
  return "info";
}

std::string Ipv4::str() const {
  return std::to_string((value >> 24) & 0xFF) + "." + std::to_string((value >> 16) & 0xFF) + "." +
         std::to_string((value >> 8) & 0xFF) + "." + std::to_string(value & 0xFF);
}

std::optional<Ipv4> Ipv4::parse(const std::string& s) {
  if (s.empty() || s.size() > 15) return std::nullopt;
  std::uint32_t out = 0;
  int parts = 0;
  std::size_t i = 0;
  while (parts < 4) {
    if (i >= s.size() || !std::isdigit(static_cast<unsigned char>(s[i]))) return std::nullopt;
    std::size_t start = i;
    unsigned v = 0;
    while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) {
      v = v * 10 + static_cast<unsigned>(s[i] - '0');
      if (v > 255 || i - start >= 3) return std::nullopt;
      ++i;
    }
    if (i - start > 1 && s[start] == '0') return std::nullopt;  // no leading zeros (octal ambiguity)
    out = (out << 8) | v;
    ++parts;
    if (parts < 4) {
      if (i >= s.size() || s[i] != '.') return std::nullopt;
      ++i;
    }
  }
  if (i != s.size()) return std::nullopt;
  return Ipv4{out};
}

static std::uint32_t maskFor(int prefix) {
  return prefix <= 0 ? 0u : (prefix >= 32 ? 0xFFFFFFFFu : ~((1u << (32 - prefix)) - 1u));
}

std::optional<Cidr> Cidr::parse(const std::string& s) {
  auto slash = s.find('/');
  std::string ip = slash == std::string::npos ? s : s.substr(0, slash);
  auto a = Ipv4::parse(ip);
  if (!a) return std::nullopt;
  int prefix = 32;
  if (slash != std::string::npos) {
    std::string p = s.substr(slash + 1);
    if (p.empty() || p.size() > 2) return std::nullopt;
    prefix = 0;
    for (char c : p) {
      if (!std::isdigit(static_cast<unsigned char>(c))) return std::nullopt;
      prefix = prefix * 10 + (c - '0');
    }
    if (prefix > 32) return std::nullopt;
  }
  Cidr c;
  c.prefix = prefix;
  c.network = Ipv4{a->value & maskFor(prefix)};
  return c;
}

Cidr Cidr::fromAddressMask(Ipv4 addr, Ipv4 mask) {
  int prefix = 0;
  std::uint32_t m = mask.value;
  while (prefix < 32 && (m & 0x80000000u)) {
    ++prefix;
    m <<= 1;
  }
  Cidr c;
  c.prefix = prefix;
  c.network = Ipv4{addr.value & maskFor(prefix)};
  return c;
}

Ipv4 Cidr::mask() const { return Ipv4{maskFor(prefix)}; }
Ipv4 Cidr::broadcast() const { return Ipv4{network.value | ~maskFor(prefix)}; }
std::uint64_t Cidr::size() const { return std::uint64_t{1} << (32 - prefix); }
bool Cidr::contains(Ipv4 a) const { return (a.value & maskFor(prefix)) == network.value; }
std::string Cidr::str() const { return network.str() + "/" + std::to_string(prefix); }

std::vector<Ipv4> Cidr::hosts() const {
  std::vector<Ipv4> out;
  std::uint64_t n = size();
  std::uint64_t first = 0, last = n - 1;
  if (prefix <= 30) {
    first = 1;
    last = n - 2;
  }
  out.reserve(static_cast<std::size_t>(last - first + 1));
  for (std::uint64_t i = first; i <= last; ++i) out.push_back(Ipv4{network.value + static_cast<std::uint32_t>(i)});
  return out;
}

static bool in(Ipv4 a, std::uint32_t net, int prefix) { return (a.value & maskFor(prefix)) == net; }

AddressScope classify(Ipv4 a) {
  if (in(a, 0x7F000000u, 8)) return AddressScope::Loopback;
  if (in(a, 0x0A000000u, 8) || in(a, 0xAC100000u, 12) || in(a, 0xC0A80000u, 16)) return AddressScope::Private;
  if (in(a, 0xA9FE0000u, 16)) return AddressScope::LinkLocal;
  if (in(a, 0x64400000u, 10)) return AddressScope::SharedCgnat;
  if (in(a, 0x00000000u, 8) || in(a, 0xE0000000u, 4) || in(a, 0xF0000000u, 4) ||
      in(a, 0xC0000200u, 24) /* TEST-NET-1 */ || in(a, 0xC6336400u, 24) /* TEST-NET-2 */ ||
      in(a, 0xCB007100u, 24) /* TEST-NET-3 */ || in(a, 0xC6120000u, 15) /* benchmarking */)
    return AddressScope::Reserved;
  return AddressScope::Public;
}

const char* scopeId(AddressScope s) {
  switch (s) {
    case AddressScope::Loopback: return "loopback";
    case AddressScope::Private: return "private";
    case AddressScope::LinkLocal: return "link_local";
    case AddressScope::SharedCgnat: return "shared_cgnat";
    case AddressScope::Public: return "public";
    case AddressScope::Reserved: return "reserved";
  }
  return "reserved";
}

bool isLocalScope(AddressScope s) {
  return s == AddressScope::Loopback || s == AddressScope::Private || s == AddressScope::LinkLocal;
}

Result<SubnetInfo> subnetInfo(const std::string& input) {
  std::string s = input;
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
  std::optional<Ipv4> addr;
  int prefix = -1;
  auto sp = s.find(' ');
  if (sp != std::string::npos) {
    addr = Ipv4::parse(s.substr(0, sp));
    auto m = Ipv4::parse(s.substr(s.find_first_not_of(' ', sp)));
    if (!addr || !m) return Result<SubnetInfo>::fail("error.invalid_subnet", {{"input", input}});
    // The mask must be contiguous.
    std::uint32_t inv = ~m->value;
    if ((inv & (inv + 1)) != 0) return Result<SubnetInfo>::fail("error.invalid_netmask", {{"input", input}});
    prefix = Cidr::fromAddressMask(*addr, *m).prefix;
  } else {
    auto slash = s.find('/');
    addr = Ipv4::parse(slash == std::string::npos ? s : s.substr(0, slash));
    auto c = Cidr::parse(s);
    if (!addr || !c) return Result<SubnetInfo>::fail("error.invalid_subnet", {{"input", input}});
    prefix = c->prefix;
  }
  SubnetInfo info;
  info.cidr.prefix = prefix;
  info.cidr.network = Ipv4{addr->value & maskFor(prefix)};
  info.mask = info.cidr.mask();
  info.wildcard = Ipv4{~info.mask.value};
  info.broadcast = info.cidr.broadcast();
  info.addresses = info.cidr.size();
  if (prefix == 32) {
    info.usableHosts = 1;
    info.firstHost = info.lastHost = info.cidr.network;
  } else if (prefix == 31) {  // RFC 3021 point-to-point
    info.usableHosts = 2;
    info.firstHost = info.cidr.network;
    info.lastHost = info.broadcast;
  } else {
    info.usableHosts = info.addresses - 2;
    info.firstHost = Ipv4{info.cidr.network.value + 1};
    info.lastHost = Ipv4{info.broadcast.value - 1};
  }
  info.scope = classify(info.cidr.network);
  return info;
}

Result<bool> checkTarget(const Cidr& target, const TargetPolicy& policy) {
  if (target.size() > policy.maxAddresses)
    return Result<bool>::fail("error.network_too_large",
                              {{"size", std::to_string(target.size())}, {"max", std::to_string(policy.maxAddresses)}});
  // Blocks up to /16 never straddle the scope boundaries used by classify(),
  // so checking both ends is enough (the CLI caps maxAddresses at 65536).
  for (Ipv4 a : {target.network, target.broadcast()}) {
    std::uint32_t top = a.value >> 24;
    if (top == 0 || top >= 224) return Result<bool>::fail("error.target_reserved", {{"target", target.str()}});
    if (!isLocalScope(classify(a)) && !policy.allowPublic)
      return Result<bool>::fail("error.target_public_requires_authorization", {{"target", target.str()}});
  }
  return true;
}

}  // namespace faina
