// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Builds DNS messages for tests (fake mDNS responders and resolvers on loopback).
#include <cstdint>
#include <string>
#include <vector>

namespace faina::test {

inline std::string dnsName(const std::string& dotted) {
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

struct DnsRr {
  std::string name;
  std::uint16_t type = 1;
  std::uint32_t ttl = 120;
  std::string rdata;  // already encoded
};

inline std::string u16(std::uint16_t v) { return std::string{static_cast<char>(v >> 8), static_cast<char>(v & 0xFF)}; }
inline std::string u32(std::uint32_t v) { return u16(static_cast<std::uint16_t>(v >> 16)) + u16(static_cast<std::uint16_t>(v)); }

inline DnsRr rrA(const std::string& name, std::uint8_t a, std::uint8_t b, std::uint8_t c, std::uint8_t d, std::uint32_t ttl = 120) {
  return {name, 1, ttl, std::string{static_cast<char>(a), static_cast<char>(b), static_cast<char>(c), static_cast<char>(d)}};
}
inline DnsRr rrPtr(const std::string& name, const std::string& target) { return {name, 12, 120, dnsName(target)}; }
inline DnsRr rrCname(const std::string& name, const std::string& target, std::uint32_t ttl = 120) {
  return {name, 5, ttl, dnsName(target)};
}
inline DnsRr rrSrv(const std::string& name, std::uint16_t port, const std::string& target) {
  return {name, 33, 120, u16(0) + u16(0) + u16(port) + dnsName(target)};
}
inline DnsRr rrTxt(const std::string& name, const std::vector<std::string>& strings) {
  std::string rd;
  for (const auto& s : strings) rd += static_cast<char>(s.size()) + s;
  return {name, 16, 120, rd};
}

// A response: id, flags (rcode in the low 4 bits), the question echoed, answers and
// additional records.
inline std::string dnsResponse(std::uint16_t id, std::uint16_t flags, const std::string& qname, std::uint16_t qtype,
                               const std::vector<DnsRr>& answers, const std::vector<DnsRr>& additional = {}) {
  std::string m = u16(id) + u16(flags) + u16(qname.empty() ? 0 : 1) + u16(static_cast<std::uint16_t>(answers.size())) + u16(0) +
                  u16(static_cast<std::uint16_t>(additional.size()));
  if (!qname.empty()) m += dnsName(qname) + u16(qtype) + u16(1);
  for (const auto* list : {&answers, &additional})
    for (const auto& r : *list) m += dnsName(r.name) + u16(r.type) + u16(1) + u32(r.ttl) + u16(static_cast<std::uint16_t>(r.rdata.size())) + r.rdata;
  return m;
}

}  // namespace faina::test
