// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Versioned JSON export (schema: docs/schema/report-v1.schema.json).
// Stable identifiers only, so two reports can be compared later.

#include <optional>
#include <string>
#include <vector>

#include "faina/discovery.hpp"
#include "faina/http.hpp"
#include "faina/scan.hpp"
#include "faina/tls.hpp"

namespace faina {

struct ReportMeta {
  std::string command;  // "discover", "scan", "http", "tls"
  std::string target;
  std::string platform;
  std::int64_t startedAt = 0;
  bool clockPlausible = true;
};

struct HttpTargetReport {
  std::string target;
  HttpReport report;
};

struct TlsTargetReport {
  std::string target;
  std::vector<TlsVersionResult> versions;
  std::optional<CertReport> certificate;
};

struct Report {
  ReportMeta meta;
  std::optional<DiscoveryReport> discovery;
  std::vector<PortResult> ports;  // open ports only
  std::size_t portsProbed = 0;
  std::vector<ServiceInfo> services;
  std::vector<HttpTargetReport> http;
  std::vector<TlsTargetReport> tls;
  std::vector<Finding> findings;
  std::vector<Message> notes;
  bool cancelled = false;
};

std::string exportJson(const Report& report);

}  // namespace faina
