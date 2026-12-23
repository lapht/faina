// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// TLS: version probing with our own minimal ClientHello (modern libraries no
// longer speak TLS 1.0/1.1), certificate inspection with mbedTLS, and a small
// TLS client used by the HTTPS checks.

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "faina/engine.hpp"
#include "faina/ipv4.hpp"
#include "faina/message.hpp"
#include "faina/platform.hpp"

namespace faina {

constexpr std::uint16_t kSsl30 = 0x0300, kTls10 = 0x0301, kTls11 = 0x0302, kTls12 = 0x0303, kTls13 = 0x0304;
const char* tlsVersionId(std::uint16_t v);  // "ssl3.0", "tls1.0", ... or "unknown"

// Builds a ClientHello record offering versions [minVersion, maxVersion].
// `random64`: 32 bytes of client random followed by 32 bytes used as the X25519 key share.
std::string buildClientHello(std::uint16_t minVersion, std::uint16_t maxVersion, const std::string& sni,
                             const std::uint8_t random64[64]);

enum class VersionSupport { Accepted, Rejected, NoResponse };
const char* versionSupportId(VersionSupport s);  // "accepted", "rejected", "no_response"

struct TlsVersionResult {
  std::uint16_t version = 0;
  VersionSupport support = VersionSupport::NoResponse;
  std::uint16_t cipherSuite = 0;  // when accepted
  int alert = -1;                 // alert description when rejected with an alert
};

struct TlsProbeOptions {
  int connectTimeoutMs = 2000;
  int readTimeoutMs = 3000;
  EngineOptions engine{2, 50};
};

std::vector<TlsVersionResult> probeTlsVersions(Platform& platform, Ipv4 address, std::uint16_t port,
                                               const std::string& sni, const TlsProbeOptions& options,
                                               const CancelToken* cancel = nullptr);

struct CertInfo {
  std::string subject;  // sanitized distinguished name
  std::string issuer;
  std::string commonName;
  std::string serial;   // hex
  std::string notBefore;  // ISO 8601 UTC
  std::string notAfter;
  std::int64_t notBeforeUnix = 0;
  std::int64_t notAfterUnix = 0;
  std::vector<std::string> dnsNames;
  std::vector<std::string> ipAddresses;
  std::string signatureAlgorithm;  // "sha256", "sha1", "md5", ...
  std::string keyType;             // "RSA", "EC", ...
  std::size_t keyBits = 0;
  bool isCa = false;
  bool selfIssued = false;
  std::string sha256;      // SHA-256 of the certificate (DER), lowercase hex
  std::string spkiSha256;  // SHA-256 of the public key (SubjectPublicKeyInfo DER)
};

enum class ChainTrust { Trusted, Untrusted, Unchecked };
const char* chainTrustId(ChainTrust t);

struct TlsCertOptions {
  int connectTimeoutMs = 2000;
  int handshakeTimeoutMs = 5000;
  std::string caBundlePath;  // PEM bundle; empty: chain trust is not checked
  int expiringSoonDays = 30;
};

struct CertReport {
  bool handshakeOk = false;
  std::string error;             // error id when the handshake failed
  std::string errorDetail;       // what failed, for reports (TlsClient::errorDetail)
  std::string negotiatedVersion; // as reported by mbedTLS, e.g. "TLSv1.3"
  std::string cipherSuite;
  std::vector<CertInfo> chain;   // leaf first, as sent by the server
  ChainTrust trust = ChainTrust::Unchecked;
  std::vector<std::string> verifyIssues;  // ids: "not_trusted", "bad_key", ...
  std::string host;              // name checked against the certificate
  Ipv4 address;                  // server address
  // The server is on the user's own network (loopback, RFC 1918, link-local). A
  // self-signed certificate is normal there and reported as such, not as a broken chain.
  bool localTarget = false;
  int expiringSoonDays = 30;
  bool nameMatches = false;
  bool clockPlausible = true;
  std::int64_t now = 0;
  std::optional<std::int64_t> daysLeft;  // only when the clock is plausible
};

// `hostForName`: the name the certificate must cover (hostname or IP literal).
CertReport inspectCertificate(Platform& platform, Ipv4 address, std::uint16_t port, const std::string& hostForName,
                              const std::string& sni, const TlsCertOptions& options);

// Evaluation is separate from collection so it can be unit-tested with fixtures.
void evaluateCertificate(CertReport& report, const std::string& hostForName, std::int64_t now, int expiringSoonDays);
std::vector<Finding> certificateFindings(const CertReport& report, const std::string& target);
std::vector<Finding> versionFindings(const std::vector<TlsVersionResult>& versions, const std::string& target);

// Parses a DER/PEM certificate chain buffer into CertInfo (tests, offline tools).
std::vector<CertInfo> parseCertificateChain(const std::string& pemOrDer);

// True if `now` lies in a window that a correctly set clock could show:
// not before this build was made, not absurdly far after it.
bool isClockPlausible(std::int64_t now);
// The linked mbedTLS, e.g. "3.6.8" (shown by the app's diagnostics).
std::string tlsLibraryVersion();

// A PEM list of CA certificates as mbedTLS reads it.
struct CaBundleInfo {
  bool readable = false;
  std::size_t certificates = 0;  // parsed
  std::size_t failed = 0;        // present but rejected by mbedTLS
};
CaBundleInfo inspectCaBundle(const std::string& path);
std::int64_t buildEpoch();

// RFC 6125 host name check against a certificate (SAN first; CN only when there are no DNS SANs).
bool certificateMatchesHost(const CertInfo& cert, const std::string& host);

// Minimal blocking TLS client with timeouts, used for HTTPS.
class TlsClient {
 public:
  TlsClient(Platform& platform);
  ~TlsClient();
  TlsClient(const TlsClient&) = delete;
  TlsClient& operator=(const TlsClient&) = delete;
  // Connects and completes the handshake without verifying the peer (the
  // certificate is evaluated separately). Returns an error id or empty.
  std::string connect(Ipv4 address, std::uint16_t port, const std::string& sni, int connectTimeoutMs, int handshakeTimeoutMs);
  bool writeAll(const std::string& data, int timeoutMs);
  // Reads until `complete` returns true, EOF, `maxBytes` or the timeout.
  std::string readUntil(const std::function<bool(const std::string&)>& complete, std::size_t maxBytes, int timeoutMs);
  // Raw chain of the peer (DER), leaf first.
  std::vector<std::string> peerChainDer() const;
  std::string version() const;
  std::string cipherSuite() const;
  // After a failed connect(): "mbedtls -0x7780 step 2", "timeout step 1", "errno 111".
  std::string errorDetail() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Shared helper: non-blocking connect with timeout. Returns a socket fd or -1
// (errno set). The fd is left non-blocking.
int connectWithTimeout(Ipv4 address, std::uint16_t port, int timeoutMs, int* error);

}  // namespace faina
