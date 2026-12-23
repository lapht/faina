// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// UPnP port map inspector (#25): finds the Internet gateway with SSDP, reads its
// device description and lists the port mappings with the read-only action
// GetGenericPortMappingEntry, index after index, until the router says the list ended.
// Nothing here adds, changes or deletes a mapping. NAT-PMP and PCP are out of scope.
//
// Router answers are hostile input: every body is size-limited and parsed with the
// bounded XML parser (no DTD, no entities), and only URLs on the address that
// answered the SSDP search are ever fetched.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "faina/discovery.hpp"
#include "faina/ipv4.hpp"
#include "faina/message.hpp"
#include "faina/parsers.hpp"
#include "faina/platform.hpp"

namespace faina {

// One SSDP answer (M-SEARCH response), headers sanitized.
struct SsdpResponse {
  Ipv4 from;
  std::string st, usn, server, location;
};
// Sends one M-SEARCH for `searchTarget` and collects the answers.
std::vector<SsdpResponse> ssdpQuery(Platform& platform, const SsdpOptions& options, const std::string& searchTarget,
                                    const CancelToken* cancel = nullptr);

// "http://a.b.c.d[:port]/path" -> parts. Only plain HTTP and IPv4 literals are
// accepted: a host name would need DNS and could point anywhere.
struct HttpUrl {
  Ipv4 address;
  std::uint16_t port = 80;
  std::string path = "/";
};
std::optional<HttpUrl> parseHttpUrl(const std::string& url);
// Resolves `ref` (absolute URL or path) against `base`.
std::optional<HttpUrl> resolveUrl(const HttpUrl& base, const std::string& ref);

// A small HTTP/1.1 client for the router: one request, Connection: close, the body
// read up to maxBytes (Content-Length, chunked or until close), with timeouts.
struct HttpResponse {
  bool ok = false;        // a response head was parsed
  std::string error;      // error id when !ok
  int status = 0;
  std::string body;
  bool truncated = false; // body longer than maxBytes
};
struct HttpFetchOptions {
  int connectTimeoutMs = 2000;
  int totalTimeoutMs = 5000;
  std::size_t maxBytes = 64 * 1024;
};
HttpResponse httpRequest(Platform& platform, const HttpUrl& url, const std::string& method, const std::string& extraHeaders,
                         const std::string& body, const HttpFetchOptions& options, const CancelToken* cancel = nullptr);

struct UpnpMapping {
  std::string remoteHost;  // "" = any
  std::uint16_t externalPort = 0;
  std::string protocol;  // "TCP", "UDP"
  std::uint16_t internalPort = 0;
  std::string internalClient;  // as reported (usually an IPv4 address)
  bool enabled = true;
  std::string description;
  std::uint32_t leaseSeconds = 0;  // 0 = permanent
};

enum class UpnpStatus {
  NoGateway,     // nobody answered the SSDP search for an Internet gateway
  NotSupported,  // a gateway answered, but offers no WAN connection service or no listing
  Refused,       // the router refused to list (e.g. 606 Action not authorized)
  Listed,        // the list was read (possibly empty)
  Failed,        // the description or a SOAP answer could not be read
};
const char* upnpStatusId(UpnpStatus s);  // "no_gateway", "not_supported", "refused", "listed", "failed"

struct UpnpReport {
  UpnpStatus status = UpnpStatus::NoGateway;
  Ipv4 gateway;
  std::string location;      // description URL (sanitized)
  std::string friendlyName;  // sanitized
  std::string model;         // manufacturer + model (sanitized)
  std::string serviceType;   // WANIPConnection:1/2 or WANPPPConnection:1
  std::vector<UpnpMapping> mappings;
  bool truncated = false;    // stopped at maxEntries (an endless list)
  bool cancelled = false;
  Message detail;            // why: error id or note id with params
  std::vector<Finding> findings;
};

struct UpnpOptions {
  SsdpOptions ssdp;           // tests point it at a fake router on 127.0.0.1
  HttpFetchOptions http;
  std::size_t maxEntries = 128;
  // When set, only this address may be the gateway (the router the network gives).
  std::optional<Ipv4> expectedGateway;
};

UpnpReport inspectUpnp(Platform& platform, const UpnpOptions& options, const CancelToken* cancel = nullptr,
                       const ProgressFn& progress = {});

// Pure parts, unit-tested without the network.
struct UpnpDescription {
  std::string friendlyName, model, serviceType, controlUrl;
  bool hasWanService = false;
};
// Errors: error.upnp_xml{reason}.
Result<UpnpDescription> parseUpnpDescription(std::string_view xml);
struct SoapEntry {
  bool ok = false;
  UpnpMapping mapping;
  int faultCode = 0;  // UPnPError errorCode when the answer is a SOAP fault
  bool malformed = false;
};
SoapEntry parsePortMappingResponse(std::string_view xml);
std::vector<Finding> upnpFindings(const UpnpReport& report);

}  // namespace faina
