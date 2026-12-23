// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/findings.hpp"

namespace faina {

const std::vector<FindingInfo>& findingCatalog() {
  static const std::vector<FindingInfo> catalog = {
      // Services
      {"telnet_open", Severity::High, "cleartext-protocols", {"port"}},
      {"ftp_cleartext", Severity::Medium, "cleartext-protocols", {"port"}},
      {"remote_desktop_open", Severity::Medium, "exposed-services", {"port", "service"}},
      {"smb_open", Severity::Low, "exposed-services", {"port"}},
      {"database_exposed", Severity::Medium, "exposed-services", {"port", "service"}},
      {"docker_api_open", Severity::High, "exposed-services", {"port"}},
      {"version_disclosed", Severity::Low, "version-disclosure", {"port", "service", "product", "version"}},
      {"unknown_service", Severity::Info, "service-identification", {"port"}},
      // Discovery
      {"upnp_present", Severity::Info, "local-discovery", {"server"}},
      {"mdns_services", Severity::Info, "local-discovery", {"count"}},
      // UPnP port mappings (#25)
      {"upnp_mappings_readable", Severity::Info, "upnp-port-mapping", {"count"}},
      {"upnp_mapping", Severity::Low, "upnp-port-mapping", {"protocol", "external", "client", "internal", "description"}},
      {"upnp_mapping_sensitive", Severity::Medium, "upnp-port-mapping", {"protocol", "external", "client", "internal", "description"}},
      // What devices reveal (#28)
      {"privacy_personal_name", Severity::Info, "what-devices-reveal", {"count"}},
      {"privacy_unique_id", Severity::Info, "what-devices-reveal", {"count"}},
      // DNS (#27)
      {"dns_answers_differ", Severity::Info, "dns-split-horizon", {"name"}},
      {"dns_internal_name_public", Severity::Low, "dns-split-horizon", {"name", "resolver", "addresses"}},
      {"dns_public_name_private_address", Severity::Low, "dns-split-horizon", {"name", "addresses", "resolver"}},
      {"dns_nxdomain_rewritten", Severity::Low, "dns-split-horizon", {"resolver", "addresses"}},
      // Guest network isolation (#26)
      {"guest_not_isolated", Severity::Medium, "guest-network-isolation", {}},
      // HTTP
      {"http_no_https_redirect", Severity::Medium, "https-redirect", {"port"}},
      {"http_hsts_missing", Severity::Medium, "http-security-headers", {}},
      {"http_csp_missing", Severity::Low, "http-security-headers", {}},
      {"http_nosniff_missing", Severity::Low, "http-security-headers", {}},
      {"http_clickjacking_unprotected", Severity::Low, "http-security-headers", {}},
      {"http_referrer_policy_missing", Severity::Info, "http-security-headers", {}},
      {"http_server_version", Severity::Low, "version-disclosure", {"server"}},
      {"http_powered_by", Severity::Low, "version-disclosure", {"value"}},
      {"http_cookie_insecure", Severity::Medium, "http-security-headers", {"cookie", "missing"}},
      // TLS
      {"tls_ssl3_accepted", Severity::High, "tls-versions", {}},
      {"tls_legacy_accepted", Severity::Medium, "tls-versions", {"version"}},
      {"tls_no_tls13", Severity::Info, "tls-versions", {}},
      {"tls_cert_expired", Severity::High, "certificates", {"not_after", "days"}},
      {"tls_cert_not_yet_valid", Severity::Medium, "certificates", {"not_before"}},
      {"tls_cert_expiring_soon", Severity::Low, "certificates", {"not_after", "days"}},
      {"tls_cert_name_mismatch", Severity::High, "certificates", {"host", "names"}},
      {"tls_cert_self_signed", Severity::Medium, "certificates", {"subject"}},
      {"tls_cert_self_signed_local", Severity::Low, "certificates", {"subject"}},
      {"tls_chain_untrusted", Severity::Medium, "certificates", {"reason"}},
      {"tls_chain_unchecked", Severity::Info, "certificates", {}},
      {"tls_weak_signature", Severity::Medium, "certificates", {"algorithm"}},
      {"tls_weak_key", Severity::Medium, "certificates", {"key_type", "bits"}},
      {"clock_unreliable", Severity::Info, "certificates", {"now"}},
  };
  return catalog;
}

const char* severityTone(Severity s) {
  switch (s) {
    case Severity::High:
      return "risk";
    case Severity::Medium:
    case Severity::Low:
      return "warning";
    case Severity::Info:
      break;
  }
  return "info";
}

const FindingInfo* findFindingInfo(const std::string& id) {
  for (const auto& f : findingCatalog())
    if (id == f.id) return &f;
  return nullptr;
}

Finding makeFinding(const std::string& id, Params params, std::string target, std::string evidence) {
  Finding f;
  f.id = id;
  f.params = std::move(params);
  f.target = std::move(target);
  f.evidence = std::move(evidence);
  if (const FindingInfo* info = findFindingInfo(id)) {
    f.severity = info->severity;
    f.lesson = info->lesson;
  }
  return f;
}

}  // namespace faina
