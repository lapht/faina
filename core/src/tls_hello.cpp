// SPDX-License-Identifier: GPL-3.0-or-later
// Hand-built ClientHello and version probing (RFC 2246, 4346, 5246, 8446).
#include <algorithm>

#include "faina/findings.hpp"
#include "faina/parsers.hpp"
#include "faina/tls.hpp"

namespace faina {

const char* tlsVersionId(std::uint16_t v) {
  switch (v) {
    case kSsl30: return "ssl3.0";
    case kTls10: return "tls1.0";
    case kTls11: return "tls1.1";
    case kTls12: return "tls1.2";
    case kTls13: return "tls1.3";
    default: return "unknown";
  }
}

const char* versionSupportId(VersionSupport s) {
  switch (s) {
    case VersionSupport::Accepted: return "accepted";
    case VersionSupport::Rejected: return "rejected";
    case VersionSupport::NoResponse: return "no_response";
  }
  return "no_response";
}

namespace {

void u8(std::string& o, unsigned v) { o += static_cast<char>(v & 0xFF); }
void u16(std::string& o, unsigned v) {
  u8(o, v >> 8);
  u8(o, v);
}
void u24(std::string& o, std::size_t v) {
  u8(o, static_cast<unsigned>(v >> 16));
  u16(o, static_cast<unsigned>(v & 0xFFFF));
}

void ext(std::string& o, unsigned type, const std::string& body) {
  u16(o, type);
  u16(o, static_cast<unsigned>(body.size()));
  o += body;
}

}  // namespace

std::string buildClientHello(std::uint16_t minVersion, std::uint16_t maxVersion, const std::string& sni,
                             const std::uint8_t random64[64]) {
  const bool offer13 = maxVersion >= kTls13;
  std::string body;
  u16(body, offer13 ? kTls12 : maxVersion);  // legacy_version
  body.append(reinterpret_cast<const char*>(random64), 32);
  if (offer13) {  // middlebox compatibility: 32-byte legacy session id
    u8(body, 32);
    body.append(reinterpret_cast<const char*>(random64), 32);
  } else {
    u8(body, 0);
  }

  std::vector<unsigned> suites;
  if (offer13) suites.insert(suites.end(), {0x1301, 0x1302, 0x1303});
  if (minVersion <= kTls12) {
    if (maxVersion >= kTls12)
      suites.insert(suites.end(), {0xC02B, 0xC02F, 0xC02C, 0xC030, 0xCCA9, 0xCCA8, 0x009E, 0x009F, 0x009C, 0x009D});
    // CBC suites understood by SSL 3.0 - TLS 1.2 servers.
    suites.insert(suites.end(), {0xC009, 0xC013, 0xC00A, 0xC014, 0x0033, 0x0039, 0x002F, 0x0035, 0x000A, 0x0005, 0x0004});
  }
  suites.push_back(0x00FF);  // TLS_EMPTY_RENEGOTIATION_INFO_SCSV
  u16(body, static_cast<unsigned>(suites.size() * 2));
  for (unsigned s : suites) u16(body, s);
  u8(body, 1);  // compression methods: null only
  u8(body, 0);

  if (maxVersion > kSsl30) {  // SSL 3.0 predates extensions
    std::string exts;
    if (!sni.empty() && sni.size() < 256) {
      std::string e;
      u16(e, static_cast<unsigned>(sni.size() + 3));
      u8(e, 0);  // host_name
      u16(e, static_cast<unsigned>(sni.size()));
      e += sni;
      ext(exts, 0x0000, e);
    }
    std::string groups;
    u16(groups, 6);
    u16(groups, 0x001D);  // x25519
    u16(groups, 0x0017);  // secp256r1
    u16(groups, 0x0018);  // secp384r1
    ext(exts, 0x000A, groups);
    ext(exts, 0x000B, std::string("\x01\x00", 2));  // ec_point_formats: uncompressed
    if (maxVersion >= kTls12) {
      std::string sig;
      const unsigned algs[] = {0x0403, 0x0503, 0x0804, 0x0805, 0x0806, 0x0401, 0x0501, 0x0601, 0x0807, 0x0201, 0x0203};
      u16(sig, static_cast<unsigned>(sizeof algs / sizeof algs[0] * 2));
      for (unsigned a : algs) u16(sig, a);
      ext(exts, 0x000D, sig);
    }
    if (offer13) {
      std::string sv;
      std::vector<unsigned> versions;
      for (unsigned v = maxVersion; v >= std::max<unsigned>(minVersion, kTls10); --v) versions.push_back(v);
      u8(sv, static_cast<unsigned>(versions.size() * 2));
      for (unsigned v : versions) u16(sv, v);
      ext(exts, 0x002B, sv);
      std::string ks;
      u16(ks, 36);
      u16(ks, 0x001D);
      u16(ks, 32);
      ks.append(reinterpret_cast<const char*>(random64 + 32), 32);
      ext(exts, 0x0033, ks);
      ext(exts, 0x002D, std::string("\x01\x01", 2));  // psk_key_exchange_modes: psk_dhe_ke
    }
    ext(exts, 0xFF01, std::string("\x00", 1));  // renegotiation_info (empty)
    u16(body, static_cast<unsigned>(exts.size()));
    body += exts;
  }

  std::string hs;
  u8(hs, 1);  // client_hello
  u24(hs, body.size());
  hs += body;
  std::string rec;
  u8(rec, 22);
  u16(rec, maxVersion == kSsl30 ? kSsl30 : kTls10);  // record version, as common clients do
  u16(rec, static_cast<unsigned>(hs.size()));
  rec += hs;
  return rec;
}

std::vector<TlsVersionResult> probeTlsVersions(Platform& platform, Ipv4 address, std::uint16_t port,
                                               const std::string& sni, const TlsProbeOptions& options,
                                               const CancelToken* cancel) {
  const std::uint16_t versions[] = {kSsl30, kTls10, kTls11, kTls12, kTls13};
  std::vector<TcpTask> tasks;
  for (std::uint16_t v : versions) {
    std::uint8_t rnd[64];
    if (!platform.randomBytes(rnd, sizeof rnd)) return {};
    TcpTask t;
    t.address = address;
    t.port = port;
    t.payload = buildClientHello(v, v, sni, rnd);
    t.maxRead = 32 * 1024;
    t.connectTimeoutMs = options.connectTimeoutMs;
    t.readTimeoutMs = options.readTimeoutMs;
    t.complete = [](const std::string& d) {
      return parseTlsReply(reinterpret_cast<const std::uint8_t*>(d.data()), d.size()).kind != TlsReplyKind::Incomplete;
    };
    tasks.push_back(std::move(t));
  }
  auto res = runTcpTasks(platform, tasks, options.engine, cancel, {}, "phase.tls_versions");
  std::vector<TlsVersionResult> out;
  for (std::size_t i = 0; i < res.size(); ++i) {
    TlsVersionResult r;
    r.version = versions[i];
    if (res[i].state == TcpState::Open) {
      TlsReply rep = parseTlsReply(reinterpret_cast<const std::uint8_t*>(res[i].data.data()), res[i].data.size());
      if ((rep.kind == TlsReplyKind::ServerHello || rep.kind == TlsReplyKind::HelloRetryRequest) &&
          rep.selectedVersion == versions[i]) {
        r.support = VersionSupport::Accepted;
        r.cipherSuite = rep.cipherSuite;
      } else if (rep.kind == TlsReplyKind::Alert) {
        r.support = VersionSupport::Rejected;
        r.alert = rep.alertDescription;
      } else if (rep.kind == TlsReplyKind::ServerHello || rep.kind == TlsReplyKind::HelloRetryRequest) {
        r.support = VersionSupport::Rejected;  // negotiated something else
      } else {
        // Closed without a TLS answer: most stacks do this for disabled versions.
        r.support = res[i].peerClosed ? VersionSupport::Rejected : VersionSupport::NoResponse;
      }
    }
    out.push_back(r);
  }
  return out;
}

std::vector<Finding> versionFindings(const std::vector<TlsVersionResult>& versions, const std::string& target) {
  std::vector<Finding> out;
  bool any = false, has13 = false;
  for (const auto& v : versions) {
    if (v.support != VersionSupport::Accepted) continue;
    any = true;
    if (v.version == kSsl30) out.push_back(makeFinding("tls_ssl3_accepted", {}, target));
    else if (v.version == kTls10 || v.version == kTls11)
      out.push_back(makeFinding("tls_legacy_accepted", {{"version", tlsVersionId(v.version)}}, target));
    else if (v.version == kTls13) has13 = true;
  }
  if (any && !has13) out.push_back(makeFinding("tls_no_tls13", {}, target));
  return out;
}

}  // namespace faina
