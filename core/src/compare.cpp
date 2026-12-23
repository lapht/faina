// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/compare.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

#include "faina/text.hpp"
#include "faina/version.hpp"

namespace faina {

namespace {

using json = nlohmann::json;

// Splits "a.b.c.d:port" (or "a.b.c.d"); port 0 when there is none.
std::optional<std::pair<Ipv4, std::uint16_t>> splitTarget(const std::string& target) {
  std::string addr = target;
  unsigned long port = 0;
  auto colon = target.rfind(':');
  if (colon != std::string::npos) {
    addr = target.substr(0, colon);
    if (!parseUint(target.substr(colon + 1), 65535, port)) return std::nullopt;
  }
  auto a = Ipv4::parse(addr);
  if (!a) return std::nullopt;
  return std::make_pair(*a, static_cast<std::uint16_t>(port));
}

ScanViewHost& hostFor(std::map<std::uint32_t, ScanViewHost>& hosts, Ipv4 a) {
  ScanViewHost& h = hosts[a.value];
  h.address = a;
  return h;
}

std::string str(const json& o, const char* key) {
  auto it = o.find(key);
  return it != o.end() && it->is_string() ? it->get<std::string>() : std::string();
}

void strings(const json& o, const char* key, std::set<std::string>& out) {
  auto it = o.find(key);
  if (it == o.end() || !it->is_array()) return;
  for (const auto& v : *it)
    if (v.is_string()) out.insert(v.get<std::string>());
}

template <class T>
bool uintField(const json& o, const char* key, T max, T& out) {
  auto it = o.find(key);
  if (it == o.end() || !it->is_number_unsigned()) return false;
  auto v = it->get<std::uint64_t>();
  if (v > max) return false;
  out = static_cast<T>(v);
  return true;
}

std::vector<ScanViewHost> sorted(std::map<std::uint32_t, ScanViewHost>& m) {
  std::vector<ScanViewHost> out;
  out.reserve(m.size());
  for (auto& kv : m) out.push_back(std::move(kv.second));
  return out;
}

bool sharesName(const ScanViewHost& a, const ScanViewHost& b) {
  for (const auto& n : a.names)
    if (b.names.count(n)) return true;
  return false;
}

bool hasSsdp(const ScanViewHost& h) { return !h.ssdpServer.empty() || !h.ssdpType.empty(); }

// Identity evidence that two hosts at the same address are different devices.
bool contradicts(const ScanViewHost& a, const ScanViewHost& b) {
  if (!a.names.empty() && !b.names.empty() && !sharesName(a, b)) return true;
  if (hasSsdp(a) && hasSsdp(b) && (a.ssdpServer != b.ssdpServer || a.ssdpType != b.ssdpType)) return true;
  return false;
}

// A profile for guessing across addresses: SSDP identity, else the open services.
std::string profile(const ScanViewHost& h, bool usePorts) {
  if (hasSsdp(h)) return "ssdp|" + h.ssdpServer + "|" + h.ssdpType;
  if (!usePorts || h.ports.empty()) return {};
  std::string p = "ports";
  for (const auto& kv : h.ports) p += "|" + std::to_string(kv.first) + "/" + kv.second.service;
  return p;
}

}  // namespace

const char* matchBasisId(MatchBasis b) {
  switch (b) {
    case MatchBasis::AddressAndName:
      return "address_and_name";
    case MatchBasis::Address:
      return "address";
    case MatchBasis::Name:
      return "name";
    case MatchBasis::Profile:
      break;
  }
  return "profile";
}

ScanView scanViewFromReport(const Report& r) {
  ScanView v;
  v.command = r.meta.command;
  v.cancelled = r.cancelled;
  v.portsProbed = r.portsProbed;
  v.portsScanned = r.portsProbed > 0 || !r.ports.empty() || r.meta.command == "scan" || r.meta.command == "app-scan";
  std::map<std::uint32_t, ScanViewHost> hosts;
  if (r.discovery) {
    v.network = r.discovery->network.str();
    for (const auto& d : r.discovery->hosts) {
      ScanViewHost& h = hostFor(hosts, d.address);
      h.names = d.names;
      h.services = d.services;
      h.ssdpServer = d.ssdpServer;
      h.ssdpType = d.ssdpType;
    }
  }
  for (const auto& p : r.ports) hostFor(hosts, p.address).ports[p.port];
  for (const auto& s : r.services)
    hostFor(hosts, s.address).ports[s.port] = ScanViewService{s.service, s.product, s.version};
  for (const auto& f : r.findings)
    if (auto t = splitTarget(f.target)) hostFor(hosts, t->first).findings.insert({f.id, t->second});
  v.hosts = sorted(hosts);
  return v;
}

Result<ScanView> scanViewFromJson(const std::string& text) {
  json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return Result<ScanView>::fail("error.report_json");
  if (str(j, "schema") != "faina.report") return Result<ScanView>::fail("error.report_schema");
  auto ver = j.find("schema_version");
  if (ver == j.end() || !ver->is_number_integer())
    return Result<ScanView>::fail("error.report_schema");
  if (ver->get<std::int64_t>() != kReportSchemaVersion)
    return Result<ScanView>::fail("error.report_version", {{"version", std::to_string(ver->get<std::int64_t>())}});

  ScanView v;
  v.command = sanitizeForDisplay(str(j, "command"), 32);
  v.startedAt = sanitizeForDisplay(str(j, "started_at"), 32);
  auto c = j.find("cancelled");
  v.cancelled = c != j.end() && c->is_boolean() && c->get<bool>();
  std::map<std::uint32_t, ScanViewHost> hosts;

  auto disc = j.find("discovery");
  if (disc != j.end() && disc->is_object()) {
    v.network = sanitizeForDisplay(str(*disc, "network"), 32);
    auto hs = disc->find("hosts");
    if (hs != disc->end() && hs->is_array()) {
      for (const auto& o : *hs) {
        if (!o.is_object()) continue;
        auto a = Ipv4::parse(str(o, "address"));
        if (!a) continue;
        ScanViewHost& h = hostFor(hosts, *a);
        strings(o, "names", h.names);
        strings(o, "services", h.services);
        auto s = o.find("ssdp");
        if (s != o.end() && s->is_object()) {
          h.ssdpServer = str(*s, "server");
          h.ssdpType = str(*s, "type");
        }
      }
    }
  }
  auto ports = j.find("ports");
  if (ports != j.end() && ports->is_object()) {
    uintField<std::size_t>(*ports, "probed", static_cast<std::size_t>(1) << 32, v.portsProbed);
    auto open = ports->find("open");
    if (open != ports->end() && open->is_array()) {
      for (const auto& o : *open) {
        if (!o.is_object()) continue;
        auto a = Ipv4::parse(str(o, "address"));
        std::uint16_t port = 0;
        if (!a || !uintField<std::uint16_t>(o, "port", 65535, port)) continue;
        hostFor(hosts, *a).ports[port];
      }
    }
  }
  auto svcs = j.find("services");
  if (svcs != j.end() && svcs->is_array()) {
    for (const auto& o : *svcs) {
      if (!o.is_object()) continue;
      auto a = Ipv4::parse(str(o, "address"));
      std::uint16_t port = 0;
      if (!a || !uintField<std::uint16_t>(o, "port", 65535, port)) continue;
      hostFor(hosts, *a).ports[port] = ScanViewService{str(o, "service"), str(o, "product"), str(o, "version")};
    }
  }
  auto finds = j.find("findings");
  if (finds != j.end() && finds->is_array()) {
    for (const auto& o : *finds) {
      if (!o.is_object()) continue;
      auto t = splitTarget(str(o, "target"));
      std::string id = str(o, "id");
      if (t && !id.empty()) hostFor(hosts, t->first).findings.insert({id, t->second});
    }
  }
  // Text from a file is as untrusted as the network it came from.
  for (auto& kv : hosts) {
    ScanViewHost& h = kv.second;
    std::set<std::string> n, s;
    for (const auto& x : h.names) n.insert(sanitizeForDisplay(x, 256));
    for (const auto& x : h.services) s.insert(sanitizeForDisplay(x, 256));
    h.names = std::move(n);
    h.services = std::move(s);
    h.ssdpServer = sanitizeForDisplay(h.ssdpServer, 256);
    h.ssdpType = sanitizeForDisplay(h.ssdpType, 256);
    for (auto& p : h.ports) {
      p.second.service = sanitizeForDisplay(p.second.service, 64);
      p.second.product = sanitizeForDisplay(p.second.product, 128);
      p.second.version = sanitizeForDisplay(p.second.version, 128);
    }
    std::set<std::pair<std::string, std::uint16_t>> f;
    for (const auto& x : h.findings) f.insert({sanitizeForDisplay(x.first, 64), x.second});
    h.findings = std::move(f);
  }
  // Faina 0.1's app wrote ports.probed = 0 even after a port scan: the command says it.
  bool anyOpen = false;
  for (const auto& kv : hosts) anyOpen |= !kv.second.ports.empty();
  v.portsScanned = v.portsProbed > 0 || anyOpen || v.command == "scan" || v.command == "app-scan";
  v.hosts = sorted(hosts);
  return v;
}

std::size_t ScanDiff::uncertainMatches() const {
  return static_cast<std::size_t>(
      std::count_if(matched.begin(), matched.end(), [](const HostDiff& d) { return d.confidence != Confidence::High; }));
}

bool ScanDiff::empty() const {
  if (!added.empty() || !missing.empty()) return false;
  for (const auto& m : matched)
    if (!m.unchanged()) return false;
  return true;
}

ScanDiff compareScans(const ScanView& before, const ScanView& after) {
  ScanDiff d;
  d.beforeComplete = !before.cancelled;
  d.afterComplete = !after.cancelled;
  d.portsCompared = before.portsScanned && after.portsScanned;
  const auto& A = before.hosts;
  const auto& B = after.hosts;
  std::vector<int> aToB(A.size(), -1), bToA(B.size(), -1);
  std::vector<std::pair<MatchBasis, Confidence>> how(A.size());
  auto link = [&](std::size_t i, std::size_t k, MatchBasis basis, Confidence c) {
    aToB[i] = static_cast<int>(k);
    bToA[k] = static_cast<int>(i);
    how[i] = {basis, c};
  };

  // 1. Same address, unless the identities say these are two devices.
  for (std::size_t i = 0, k = 0; i < A.size() && k < B.size();) {
    if (A[i].address < B[k].address) {
      ++i;
    } else if (B[k].address < A[i].address) {
      ++k;
    } else {
      if (!contradicts(A[i], B[k])) {
        bool named = sharesName(A[i], B[k]);
        link(i, k, named ? MatchBasis::AddressAndName : MatchBasis::Address, named ? Confidence::High : Confidence::Medium);
      }
      ++i;
      ++k;
    }
  }

  // 2. A common mDNS name on another address, when exactly one host fits on each side.
  for (std::size_t i = 0; i < A.size(); ++i) {
    if (aToB[i] >= 0 || A[i].names.empty()) continue;
    int found = -1, count = 0;
    for (std::size_t k = 0; k < B.size(); ++k)
      if (bToA[k] < 0 && sharesName(A[i], B[k])) {
        found = static_cast<int>(k);
        ++count;
      }
    if (count != 1) continue;
    int back = 0;
    for (std::size_t j = 0; j < A.size(); ++j)
      if (aToB[j] < 0 && sharesName(A[j], B[static_cast<std::size_t>(found)])) ++back;
    if (back == 1) link(i, static_cast<std::size_t>(found), MatchBasis::Name, Confidence::High);
  }

  // 3. A unique profile on both sides: a guess, said as such.
  std::map<std::string, std::vector<std::size_t>> pa, pb;
  for (std::size_t i = 0; i < A.size(); ++i)
    if (aToB[i] < 0 && A[i].names.empty()) {
      std::string p = profile(A[i], d.portsCompared);
      if (!p.empty()) pa[p].push_back(i);
    }
  for (std::size_t k = 0; k < B.size(); ++k)
    if (bToA[k] < 0 && B[k].names.empty()) {
      std::string p = profile(B[k], d.portsCompared);
      if (!p.empty()) pb[p].push_back(k);
    }
  for (const auto& kv : pa) {
    auto it = pb.find(kv.first);
    if (kv.second.size() == 1 && it != pb.end() && it->second.size() == 1)
      link(kv.second[0], it->second[0], MatchBasis::Profile, Confidence::Low);
  }

  for (std::size_t i = 0; i < A.size(); ++i) {
    if (aToB[i] < 0) {
      d.missing.push_back(i);
      continue;
    }
    const ScanViewHost& a = A[i];
    const ScanViewHost& b = B[static_cast<std::size_t>(aToB[i])];
    HostDiff h;
    h.before = i;
    h.after = static_cast<std::size_t>(aToB[i]);
    h.basis = how[i].first;
    h.confidence = how[i].second;
    h.addressChanged = a.address != b.address;
    if (d.portsCompared) {
      for (const auto& kv : b.ports) {
        auto it = a.ports.find(kv.first);
        if (it == a.ports.end()) {
          h.opened.push_back({kv.first, d.beforeComplete});
        } else if (!(it->second == kv.second) && !it->second.service.empty() && !kv.second.service.empty()) {
          h.changed.push_back({kv.first, it->second, kv.second});
        }
      }
      for (const auto& kv : a.ports)
        if (!b.ports.count(kv.first)) h.closed.push_back({kv.first, d.afterComplete});
    }
    for (const auto& f : b.findings)
      if (!a.findings.count(f)) h.findingsNew.push_back(f);
    for (const auto& f : a.findings)
      if (!b.findings.count(f)) h.findingsGone.push_back(f);
    d.matched.push_back(std::move(h));
  }
  for (std::size_t k = 0; k < B.size(); ++k)
    if (bToA[k] < 0) d.added.push_back(k);

  if (!d.beforeComplete) d.notes.push_back({"note.compare_before_incomplete", {}});
  if (!d.afterComplete) d.notes.push_back({"note.compare_after_incomplete", {}});
  if (!d.portsCompared) d.notes.push_back({"note.compare_no_ports", {}});
  if (d.portsCompared && before.portsProbed != after.portsProbed && before.hosts.size() == after.hosts.size())
    d.notes.push_back({"note.compare_ports_probed_differ",
                       {{"before", std::to_string(before.portsProbed)}, {"after", std::to_string(after.portsProbed)}}});
  if (!before.network.empty() && !after.network.empty() && before.network != after.network)
    d.notes.push_back({"note.compare_network_differs", {{"before", before.network}, {"after", after.network}}});
  if (d.uncertainMatches() > 0)
    d.notes.push_back({"note.compare_uncertain", {{"count", std::to_string(d.uncertainMatches())}}});
  if (!d.missing.empty()) d.notes.push_back({"note.compare_missing_meaning", {}});
  return d;
}

std::string scanDiffJson(const ScanView& before, const ScanView& after, const ScanDiff& d) {
  using ojson = nlohmann::ordered_json;
  auto hostRef = [](const ScanViewHost& h) {
    ojson o{{"address", h.address.str()}};
    if (!h.names.empty()) o["names"] = h.names;
    return o;
  };
  auto svc = [](const ScanViewService& s) { return ojson{{"service", s.service}, {"product", s.product}, {"version", s.version}}; };
  auto findings = [](const std::vector<std::pair<std::string, std::uint16_t>>& v) {
    ojson a = ojson::array();
    for (const auto& f : v) a.push_back({{"id", f.first}, {"port", f.second}});
    return a;
  };
  ojson j;
  j["schema"] = "faina.compare";
  j["schema_version"] = 1;
  j["before"] = {{"started_at", before.startedAt}, {"complete", d.beforeComplete}, {"hosts", before.hosts.size()}};
  j["after"] = {{"started_at", after.startedAt}, {"complete", d.afterComplete}, {"hosts", after.hosts.size()}};
  j["ports_compared"] = d.portsCompared;
  ojson added = ojson::array(), missing = ojson::array(), matched = ojson::array();
  for (auto k : d.added) added.push_back(hostRef(after.hosts[k]));
  for (auto i : d.missing) missing.push_back(hostRef(before.hosts[i]));
  for (const auto& m : d.matched) {
    ojson o{{"before", hostRef(before.hosts[m.before])},
            {"after", hostRef(after.hosts[m.after])},
            {"basis", matchBasisId(m.basis)},
            {"confidence", confidenceId(m.confidence)},
            {"address_changed", m.addressChanged}};
    ojson op = ojson::array(), cl = ojson::array(), ch = ojson::array();
    for (const auto& p : m.opened) op.push_back({{"port", p.port}, {"proven", p.proven}});
    for (const auto& p : m.closed) cl.push_back({{"port", p.port}, {"proven", p.proven}});
    for (const auto& c : m.changed) ch.push_back({{"port", c.port}, {"before", svc(c.before)}, {"after", svc(c.after)}});
    o["opened"] = op;
    o["closed"] = cl;
    o["changed"] = ch;
    o["findings_new"] = findings(m.findingsNew);
    o["findings_gone"] = findings(m.findingsGone);
    matched.push_back(std::move(o));
  }
  j["added"] = added;
  j["missing"] = missing;
  j["matched"] = matched;
  ojson notes = ojson::array();
  for (const auto& n : d.notes) {
    ojson p = ojson::object();
    for (const auto& kv : n.params) p[kv.first] = kv.second;
    notes.push_back({{"id", n.id}, {"params", p}});
  }
  j["notes"] = notes;
  return j.dump(2, ' ', true, ojson::error_handler_t::replace) + "\n";
}

}  // namespace faina
