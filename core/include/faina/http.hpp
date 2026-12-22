// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// HTTP checks: security headers, redirect to HTTPS, information exposed by
// the server. One GET request per check, redirects are reported, not followed.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "faina/ipv4.hpp"
#include "faina/message.hpp"
#include "faina/parsers.hpp"
#include "faina/platform.hpp"

namespace faina {

struct HttpCheckOptions {
  int connectTimeoutMs = 2000;
  int readTimeoutMs = 4000;
  std::size_t maxBytes = kMaxHttpHeadBytes;
};

struct HttpTarget {
  Ipv4 address;
  std::uint16_t port = 80;
  bool tls = false;
  std::string host;  // Host header and SNI; defaults to the address
  std::string path = "/";
};

struct HttpReport {
  bool ok = false;
  std::string error;  // error id when no response was parsed
  int status = 0;
  std::vector<HttpHeader> headers;   // sanitized
  std::string location;              // sanitized Location header
  bool redirectsToHttps = false;
  std::vector<Finding> findings;
};

HttpReport checkHttp(Platform& platform, const HttpTarget& target, const HttpCheckOptions& options = {});

// Pure analysis of a response head (unit-tested without the network).
std::vector<Finding> analyzeHttpHead(const HttpHead& head, const HttpTarget& target);

}  // namespace faina
