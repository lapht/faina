// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/dns_check.hpp"

#include <algorithm>

#include "faina/findings.hpp"
#include "faina/parsers.hpp"
#include "faina/text.hpp"
#include "sock.hpp"

namespace faina {

namespace {

using detail::Fd;

bool endsWithIcase(const std::string& s, const std::string& suffix) {
  return s.size() >= suffix.size() && iequals(std::string_view(s).substr(s.size() - suffix.size()), suffix);
}

std::string normalized(const std::string& name) {
  std::string n = toLowerAscii(trim(name));
  if (!n.empty() && n.back() == '.') n.pop_back();
  return n;
}

bool isPrivateAnswer(Ipv4 a) {
  AddressScope s = classify(a);
  return s == AddressScope::Private || s == AddressScope::Loopback || s == AddressScope::LinkLocal ||
         s == AddressScope::SharedCgnat;
}

bool isBlockAnswer(const DnsLookup& l) {
  // Ad-blocking resolvers answer 0.0.0.0 (or NXDOMAIN) for what they block.
  return l.rcode == 0 && !l.addresses.empty() &&
         std::all_of(l.addresses.begin(), l.addresses.end(), [](Ipv4 a) { return a.value == 0; });
}

DnsLookup lookupOnce(Platform& platform, const Endpoint& resolver, const std::string& name, int timeoutMs,
                     const CancelToken* cancel) {
  DnsLookup out;
  std::uint8_t idBytes[2] = {0, 0};
  platform.randomBytes(idBytes, sizeof idBytes);
  std::uint16_t id = static_cast<std::uint16_t>((idBytes[0] << 8) | idBytes[1]);
  std::string q = buildDnsQuery(id, name, 1);
  if (q.empty()) {
    out.error = "error.dns_bad_name";
    return out;
  }
  Fd fd(::socket(AF_INET, SOCK_DGRAM, 0));
  if (!fd.valid() || !detail::setNonBlocking(fd.get())) {
    out.error = "error.dns_socket";
    return out;
  }
  sockaddr_in to = detail::toSockaddr(resolver.address, resolver.port);
  std::uint64_t start = platform.monotonicMs();
  if (::sendto(fd.get(), q.data(), q.size(), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to) < 0) {
    out.error = "error.dns_socket";
    return out;
  }
  std::uint64_t end = start + static_cast<std::uint64_t>(std::max(100, timeoutMs));
  while (!isCancelled(cancel)) {
    std::uint64_t now = platform.monotonicMs();
    if (now >= end) break;
    pollfd p{fd.get(), POLLIN, 0};
    if (::poll(&p, 1, static_cast<int>(std::min<std::uint64_t>(end - now, 50))) <= 0) continue;
    std::uint8_t buf[4096];
    sockaddr_in from{};
    socklen_t flen = sizeof from;
    ssize_t n = ::recvfrom(fd.get(), buf, sizeof buf, 0, reinterpret_cast<sockaddr*>(&from), &flen);
    if (n <= 0) continue;
    // Only the resolver we asked, on the port we asked, answering our question.
    if (detail::fromSockaddr(from) != resolver.address || ntohs(from.sin_port) != resolver.port) continue;
    auto m = parseDnsMessage(buf, static_cast<std::size_t>(n));
    if (!m || !m->response() || m->id != id || m->questions.size() != 1 || !iequals(normalized(m->questions[0]), normalized(name)) ||
        m->questionTypes[0] != 1)
      continue;
    out.answered = true;
    out.rttMs = static_cast<int>(platform.monotonicMs() - start);
    out.rcode = m->rcode();
    out.authoritative = m->authoritative();
    out.recursionAvailable = m->recursionAvailable();
    out.truncated = m->truncated();
    bool first = true;
    for (const auto& r : m->records) {
      if (r.section != DnsRecord::Section::Answer) continue;
      if (r.type == 5 && out.cnames.size() < 16) out.cnames.push_back(sanitizeForDisplay(r.target, 253));
      if (r.type == 1 && r.a && out.addresses.size() < 32) {
        out.addresses.push_back(*r.a);
        out.ttl = first ? r.ttl : std::min(out.ttl, r.ttl);
        first = false;
      }
    }
    std::sort(out.addresses.begin(), out.addresses.end());
    out.addresses.erase(std::unique(out.addresses.begin(), out.addresses.end()), out.addresses.end());
    return out;
  }
  out.error = isCancelled(cancel) ? "error.cancelled" : "error.dns_timeout";
  return out;
}

std::string randomLabel(Platform& platform) {
  std::uint8_t b[8] = {};
  platform.randomBytes(b, sizeof b);
  static const char* hex = "0123456789abcdef";
  std::string s = "faina-";
  for (auto x : b) {
    s += hex[x >> 4];
    s += hex[x & 15];
  }
  return s;
}

std::string addrList(const std::vector<Ipv4>& v) {
  std::string s;
  for (const auto& a : v) s += (s.empty() ? "" : ", ") + a.str();
  return s;
}

}  // namespace

bool validDnsName(const std::string& raw) {
  std::string n = normalized(raw);
  if (n.empty() || n.size() > 253) return false;
  std::size_t start = 0;
  while (start <= n.size()) {
    std::size_t dot = n.find('.', start);
    std::size_t end = dot == std::string::npos ? n.size() : dot;
    std::size_t l = end - start;
    if (l == 0 || l > 63) return false;
    for (std::size_t i = start; i < end; ++i) {
      char c = n[i];
      if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    if (dot == std::string::npos) break;
    start = dot + 1;
  }
  return true;
}

NameKind nameKind(const std::string& raw) {
  std::string n = normalized(raw);
  if (n.find('.') == std::string::npos) return NameKind::Internal;
  for (const char* s : {".home.arpa", ".lan", ".local", ".internal", ".intranet", ".corp", ".home", ".localdomain", ".private"})
    if (endsWithIcase(n, s)) return NameKind::Internal;
  if (n == "home.arpa") return NameKind::Internal;
  return NameKind::Public;
}

DnsLookup lookupA(Platform& platform, const Endpoint& resolver, const std::string& name, int timeoutMs,
                  const CancelToken* cancel) {
  DnsLookup l = lookupOnce(platform, resolver, name, timeoutMs / 2 + 1, cancel);
  if (!l.answered && l.error == "error.dns_timeout") l = lookupOnce(platform, resolver, name, timeoutMs / 2 + 1, cancel);
  return l;
}

void evaluateDns(DnsCheckReport& r) {
  r.findings.clear();
  auto resolverName = [](const Endpoint& e) { return e.address.str(); };
  bool otherIsPublic = r.other && !isLocalScope(classify(r.other->address));
  for (auto& n : r.names) {
    n.notes.clear();
    n.differs = n.other && n.local.answered && n.other->answered && !n.local.sameAnswer(*n.other);
    // Internal names answered by a public resolver: the name is not as private as it looks.
    if (n.kind == NameKind::Internal && otherIsPublic && n.other && n.other->answered && n.other->rcode == 0 &&
        !n.other->addresses.empty())
      r.findings.push_back(makeFinding("dns_internal_name_public",
                                       {{"name", n.name}, {"resolver", resolverName(*r.other)}, {"addresses", addrList(n.other->addresses)}},
                                       n.name));
    // Public names that point inside: legitimate split horizon, or a rebinding risk.
    if (n.kind == NameKind::Public) {
      for (const DnsLookup* l : {&n.local, n.other ? &*n.other : nullptr}) {
        if (!l || !l->answered) continue;
        std::vector<Ipv4> priv;
        for (Ipv4 a : l->addresses)
          if (isPrivateAnswer(a)) priv.push_back(a);
        if (!priv.empty()) {
          const Endpoint& who = l == &n.local ? r.local : *r.other;
          r.findings.push_back(makeFinding("dns_public_name_private_address",
                                           {{"name", n.name}, {"addresses", addrList(priv)}, {"resolver", resolverName(who)}}, n.name));
          break;
        }
      }
    }
    if (n.differs) {
      r.findings.push_back(makeFinding("dns_answers_differ", {{"name", n.name}}, n.name));
      // Likely legitimate reasons, most common first.
      if (isBlockAnswer(n.local) || (n.local.rcode == 3 && n.other->rcode == 0)) n.notes.push_back({"note.dns_blocked_locally", {}});
      if (n.local.rcode == 0 && n.other->rcode == 0 && !n.local.addresses.empty() && !n.other->addresses.empty())
        n.notes.push_back({"note.dns_load_balancing", {}});
      if (n.kind == NameKind::Internal && n.local.rcode == 0 && n.other->rcode != 0) n.notes.push_back({"note.dns_split_horizon", {}});
    }
    if (n.other && n.local.answered && n.other->answered && n.local.ttl != n.other->ttl && !n.local.addresses.empty() &&
        n.local.addresses == n.other->addresses)
      n.notes.push_back({"note.dns_ttl_cache", {}});
  }
  // A name that cannot exist must get NXDOMAIN; an address means the resolver rewrites it.
  if (r.probe) {
    auto check = [&](const DnsLookup& l, const Endpoint& who) {
      if (l.answered && l.rcode == 0 && !l.addresses.empty())
        r.findings.push_back(makeFinding("dns_nxdomain_rewritten",
                                         {{"resolver", resolverName(who)}, {"addresses", addrList(l.addresses)}}, who.address.str(),
                                         sanitizeForDisplay(r.probe->name, 80)));
    };
    check(r.probe->local, r.local);
    if (r.probe->other && r.other) check(*r.probe->other, *r.other);
  }
}

DnsCheckReport checkDns(Platform& platform, const DnsCheckOptions& o, const CancelToken* cancel, const ProgressFn& progress) {
  DnsCheckReport r;
  r.local = o.local;
  r.other = o.other;
  std::vector<std::string> names;
  for (const auto& n : o.names)
    if (validDnsName(n) && names.size() < 16) names.push_back(normalized(n));
  std::size_t total = names.size() + (o.probeNonexistent ? 1 : 0), done = 0;
  // One question at a time, one socket at a time.
  for (const auto& name : names) {
    if (isCancelled(cancel)) break;
    if (progress) progress("phase.dns", done++, total);
    DnsNameResult res;
    res.name = name;
    res.kind = nameKind(name);
    res.local = lookupA(platform, o.local, name, o.timeoutMs, cancel);
    if (o.other && !isCancelled(cancel)) res.other = lookupA(platform, *o.other, name, o.timeoutMs, cancel);
    r.names.push_back(std::move(res));
  }
  if (o.probeNonexistent && !isCancelled(cancel)) {
    if (progress) progress("phase.dns", done++, total);
    DnsNameResult p;
    p.name = randomLabel(platform) + "." + o.probeSuffix;
    p.kind = NameKind::Public;
    p.local = lookupA(platform, o.local, p.name, o.timeoutMs, cancel);
    if (o.other && !isCancelled(cancel)) p.other = lookupA(platform, *o.other, p.name, o.timeoutMs, cancel);
    r.probe = std::move(p);
  }
  if (progress) progress("phase.dns", total, total);
  r.cancelled = isCancelled(cancel);
  evaluateDns(r);
  return r;
}

}  // namespace faina
