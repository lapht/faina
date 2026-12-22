// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TCP connect port scan and service identification.

#include <cstdint>
#include <string>
#include <vector>

#include "faina/engine.hpp"
#include "faina/ipv4.hpp"
#include "faina/message.hpp"
#include "faina/platform.hpp"
#include "faina/signatures.hpp"

namespace faina {

// The "quick" profile: ports chosen by Faina from the IANA registry and
// common home/lab devices (docs/decisions/0006-quick-port-profile.md).
const std::vector<std::uint16_t>& quickPorts();

// "22,80,8000-8010" -> sorted unique ports. Errors: error.invalid_port_list{input}.
Result<std::vector<std::uint16_t>> parsePortList(const std::string& spec, std::size_t maxPorts = 65535);

struct PortResult {
  Ipv4 address;
  std::uint16_t port = 0;
  TcpState state = TcpState::Error;
  std::uint32_t connectMs = 0;
};

struct ScanOptions {
  int connectTimeoutMs = 1200;
  EngineOptions engine{8, 10};
};

std::vector<PortResult> scanPorts(Platform& platform, const std::vector<Ipv4>& hosts,
                                  const std::vector<std::uint16_t>& ports, const ScanOptions& options,
                                  const CancelToken* cancel = nullptr, const ProgressFn& progress = {});

struct Evidence {
  std::string probe;    // "banner", "http", "tls", "port"
  std::string excerpt;  // sanitized
};

struct ServiceInfo {
  Ipv4 address;
  std::uint16_t port = 0;
  std::string service;  // "ssh", "http", "unknown"
  std::string product;
  std::string version;  // sanitized
  Confidence confidence = Confidence::Low;
  std::string signatureId;
  bool tls = false;
  std::vector<Evidence> evidence;
};

struct IdentifyOptions {
  int connectTimeoutMs = 1500;
  int bannerWaitMs = 2000;
  int probeTimeoutMs = 3000;
  std::size_t maxBytes = 8192;
  EngineOptions engine{4, 20};
  std::string httpHost;  // Host header; defaults to the address
};

// Probes each open port: wait for a banner, then an HTTP GET, then a TLS
// ClientHello (TLS before HTTP for ports hinted as TLS).
std::vector<ServiceInfo> identifyServices(Platform& platform, const std::vector<PortResult>& open,
                                          const SignatureDb& db, const IdentifyOptions& options,
                                          const CancelToken* cancel = nullptr, const ProgressFn& progress = {});

std::vector<Finding> serviceFindings(const std::vector<ServiceInfo>& services);

}  // namespace faina
