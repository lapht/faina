// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/report.hpp"

#include <ctime>
#include <nlohmann/json.hpp>

#include "faina/version.hpp"

namespace faina {

namespace {

using ojson = nlohmann::ordered_json;

ojson params(const Params& p) {
  ojson o = ojson::object();
  for (const auto& kv : p) o[kv.first] = kv.second;
  return o;
}

ojson message(const Message& m) { return ojson{{"id", m.id}, {"params", params(m.params)}}; }

std::string isoTime(std::int64_t t) {
  std::time_t tt = static_cast<std::time_t>(t);
  std::tm tm{};
  gmtime_r(&tt, &tm);
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
  return buf;
}

ojson cert(const CertInfo& c) {
  return ojson{{"subject", c.subject},
               {"issuer", c.issuer},
               {"common_name", c.commonName},
               {"serial", c.serial},
               {"not_before", c.notBefore},
               {"not_after", c.notAfter},
               {"dns_names", c.dnsNames},
               {"ip_addresses", c.ipAddresses},
               {"signature_algorithm", c.signatureAlgorithm},
               {"key_type", c.keyType},
               {"key_bits", c.keyBits},
               {"is_ca", c.isCa},
               {"self_issued", c.selfIssued},
               {"sha256", c.sha256},
               {"spki_sha256", c.spkiSha256}};
}

}  // namespace

std::string exportJson(const Report& r) {
  ojson j;
  j["schema"] = "faina.report";
  j["schema_version"] = kReportSchemaVersion;
  j["tool"] = {{"name", "faina"}, {"version", version()}, {"platform", r.meta.platform}};
  j["command"] = r.meta.command;
  j["target"] = r.meta.target;
  j["started_at"] = r.meta.clockPlausible ? ojson(isoTime(r.meta.startedAt)) : ojson(nullptr);
  j["clock_plausible"] = r.meta.clockPlausible;
  j["cancelled"] = r.cancelled;

  if (r.discovery) {
    ojson hosts = ojson::array();
    for (const auto& h : r.discovery->hosts) {
      ojson o{{"address", h.address.str()},
              {"methods", h.methods},
              {"names", h.names},
              {"services", h.services}};
      if (!h.ssdpServer.empty() || !h.ssdpType.empty()) o["ssdp"] = {{"server", h.ssdpServer}, {"type", h.ssdpType}};
      if (!h.model.empty()) o["model"] = h.model;
      if (h.rttMs >= 0) o["rtt_ms"] = h.rttMs;
      hosts.push_back(std::move(o));
    }
    ojson notes = ojson::array();
    for (const auto& n : r.discovery->notes) notes.push_back(message(n));
    j["discovery"] = {{"network", r.discovery->network.str()}, {"hosts", hosts}, {"notes", notes}};
  }

  if (r.portsProbed > 0 || !r.ports.empty()) {
    ojson ports = ojson::array();
    for (const auto& p : r.ports)
      ports.push_back({{"address", p.address.str()}, {"port", p.port}, {"state", tcpStateId(p.state)}, {"connect_ms", p.connectMs}});
    j["ports"] = {{"probed", r.portsProbed}, {"open", ports}};
  }

  if (!r.services.empty()) {
    ojson svcs = ojson::array();
    for (const auto& s : r.services) {
      ojson ev = ojson::array();
      for (const auto& e : s.evidence) ev.push_back({{"probe", e.probe}, {"excerpt", e.excerpt}});
      svcs.push_back({{"address", s.address.str()},
                      {"port", s.port},
                      {"service", s.service},
                      {"product", s.product},
                      {"version", s.version},
                      {"tls", s.tls},
                      {"confidence", confidenceId(s.confidence)},
                      {"signature", s.signatureId},
                      {"evidence", ev}});
    }
    j["services"] = svcs;
  }

  if (!r.http.empty()) {
    ojson arr = ojson::array();
    for (const auto& h : r.http) {
      ojson headers = ojson::array();
      for (const auto& hd : h.report.headers) headers.push_back({{"name", hd.name}, {"value", hd.value}});
      ojson o{{"target", h.target}, {"ok", h.report.ok}};
      if (!h.report.ok) o["error"] = h.report.error;
      o["status"] = h.report.status;
      o["location"] = h.report.location;
      o["redirects_to_https"] = h.report.redirectsToHttps;
      o["headers"] = headers;
      arr.push_back(std::move(o));
    }
    j["http"] = arr;
  }

  if (!r.tls.empty()) {
    ojson arr = ojson::array();
    for (const auto& t : r.tls) {
      ojson versions = ojson::array();
      for (const auto& v : t.versions) {
        ojson o{{"version", tlsVersionId(v.version)}, {"support", versionSupportId(v.support)}};
        if (v.support == VersionSupport::Accepted) o["cipher_suite"] = v.cipherSuite;
        if (v.alert >= 0) o["alert"] = v.alert;
        versions.push_back(std::move(o));
      }
      ojson o{{"target", t.target}, {"versions", versions}};
      if (!t.skipped.empty()) o["skipped"] = t.skipped;
      if (t.certificateAttempts > 1) o["certificate_attempts"] = t.certificateAttempts;
      if (t.certificate) {
        const CertReport& c = *t.certificate;
        ojson chain = ojson::array();
        for (const auto& ci : c.chain) chain.push_back(cert(ci));
        ojson co{{"handshake_ok", c.handshakeOk}};
        if (!c.error.empty()) co["error"] = c.error;
        if (!c.errorDetail.empty()) co["error_detail"] = c.errorDetail;
        co["negotiated_version"] = c.negotiatedVersion;
        co["cipher_suite"] = c.cipherSuite;
        co["chain"] = chain;
        co["trust"] = chainTrustId(c.trust);
        co["verify_issues"] = c.verifyIssues;
        co["name_matches"] = c.nameMatches;
        co["clock_plausible"] = c.clockPlausible;
        co["days_left"] = c.daysLeft ? ojson(*c.daysLeft) : ojson(nullptr);
        o["certificate"] = co;
      }
      arr.push_back(std::move(o));
    }
    j["tls"] = arr;
  }

  ojson findings = ojson::array();
  for (const auto& f : r.findings)
    findings.push_back({{"id", f.id},
                        {"severity", severityId(f.severity)},
                        {"target", f.target},
                        {"params", params(f.params)},
                        {"lesson", f.lesson},
                        {"evidence", f.evidence}});
  j["findings"] = findings;
  ojson notes = ojson::array();
  for (const auto& n : r.notes) notes.push_back(message(n));
  j["notes"] = notes;
  // Everything inside is sanitized, but stay ASCII-safe regardless.
  return j.dump(2, ' ', true, nlohmann::ordered_json::error_handler_t::replace) + "\n";
}

}  // namespace faina
