// SPDX-License-Identifier: GPL-3.0-or-later
// Certificate collection and evaluation with mbedTLS 3.6 LTS (PC and Switch).
#define MBEDTLS_ALLOW_PRIVATE_ACCESS 1

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/md.h>
#include <mbedtls/oid.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/version.h>
#include <mbedtls/x509_crt.h>

#include <psa/crypto.h>

static_assert(MBEDTLS_VERSION_NUMBER >= 0x03060000 && MBEDTLS_VERSION_MAJOR == 3,
              "Faina needs mbedTLS 3.6 LTS (docs/decisions/0014-mbedtls-36-on-switch.md)");

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>

#include "faina/findings.hpp"
#include "faina/text.hpp"
#include "faina/tls.hpp"
#include "sock.hpp"

#ifndef FAINA_BUILD_EPOCH
#define FAINA_BUILD_EPOCH 1796083200  // 2026-12-01T00:00:00Z fallback
#endif

namespace faina {

const char* chainTrustId(ChainTrust t) {
  switch (t) {
    case ChainTrust::Trusted: return "trusted";
    case ChainTrust::Untrusted: return "untrusted";
    case ChainTrust::Unchecked: return "unchecked";
  }
  return "unchecked";
}

std::int64_t buildEpoch() { return static_cast<std::int64_t>(FAINA_BUILD_EPOCH); }

bool isClockPlausible(std::int64_t now) {
  const std::int64_t day = 86400;
  return now >= buildEpoch() - 2 * day && now <= buildEpoch() + 15 * 365 * day;
}

int connectWithTimeout(Ipv4 address, std::uint16_t port, int timeoutMs, int* error) {
  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0 || !detail::setNonBlocking(fd)) {
    if (error) *error = errno;
    if (fd >= 0) ::close(fd);
    return -1;
  }
  detail::noSigPipe(fd);
  sockaddr_in sa = detail::toSockaddr(address, port);
  if (::connect(fd, reinterpret_cast<const sockaddr*>(&sa), sizeof sa) != 0) {
    if (!detail::wouldBlock(errno)) {
      if (error) *error = errno;
      ::close(fd);
      return -1;
    }
    pollfd p{};
    p.fd = fd;
    p.events = POLLOUT;
    int n = ::poll(&p, 1, timeoutMs);
    int soerr = 0;
    socklen_t len = sizeof soerr;
    if (n <= 0) soerr = ETIMEDOUT;
    else if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &len) != 0) soerr = errno;
    if (soerr != 0) {
      if (error) *error = soerr;
      ::close(fd);
      return -1;
    }
  }
  return fd;
}

// ---- time helpers --------------------------------------------------------------

namespace {

std::int64_t daysFromCivil(int y, unsigned m, unsigned d) {  // H. Hinnant's algorithm
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return static_cast<std::int64_t>(era) * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

std::int64_t toUnix(const mbedtls_x509_time& t) {
  return daysFromCivil(t.year, static_cast<unsigned>(t.mon), static_cast<unsigned>(t.day)) * 86400 + t.hour * 3600 +
         t.min * 60 + t.sec;
}

std::string iso(const mbedtls_x509_time& t) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%04d-%02d-%02dT%02d:%02d:%02dZ", t.year, t.mon, t.day, t.hour, t.min, t.sec);
  return buf;
}

std::string isoFromUnix(std::int64_t t) {
  std::time_t tt = static_cast<std::time_t>(t);
  std::tm tm{};
#if defined(_WIN32)
  gmtime_s(&tm, &tt);
#else
  gmtime_r(&tt, &tm);
#endif
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
  return buf;
}

std::string mdName(mbedtls_md_type_t md) {
  switch (md) {
    case MBEDTLS_MD_MD5: return "md5";
    case MBEDTLS_MD_SHA1: return "sha1";
    case MBEDTLS_MD_SHA224: return "sha224";
    case MBEDTLS_MD_SHA256: return "sha256";
    case MBEDTLS_MD_SHA384: return "sha384";
    case MBEDTLS_MD_SHA512: return "sha512";
    case MBEDTLS_MD_NONE: return "none";
    default: return "other";
  }
}

std::string dnString(const mbedtls_x509_name* dn) {
  char buf[1024];
  int n = mbedtls_x509_dn_gets(buf, sizeof buf, dn);
  return n < 0 ? std::string() : sanitizeForDisplay(std::string(buf, static_cast<std::size_t>(n)), 512);
}

std::string sha256Hex(const unsigned char* data, std::size_t len) {
  const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  unsigned char out[32];
  if (!info || mbedtls_md(info, data, len, out) != 0) return {};
  static const char hex[] = "0123456789abcdef";
  std::string s;
  for (unsigned char b : out) {
    s += hex[b >> 4];
    s += hex[b & 15];
  }
  return s;
}

// SHA-256 of the SubjectPublicKeyInfo (as in HPKP / RFC 7469): the same key gives the
// same value whatever certificate carries it (#30).
std::string spkiSha256(const mbedtls_x509_crt& c) {
  unsigned char buf[2600];
  int n = mbedtls_pk_write_pubkey_der(const_cast<mbedtls_pk_context*>(&c.pk), buf, sizeof buf);
  if (n <= 0) return {};
  return sha256Hex(buf + sizeof buf - static_cast<std::size_t>(n), static_cast<std::size_t>(n));
}

CertInfo describe(const mbedtls_x509_crt& c) {
  CertInfo ci;
  ci.sha256 = sha256Hex(c.raw.p, c.raw.len);
  ci.spkiSha256 = spkiSha256(c);
  ci.subject = dnString(&c.subject);
  ci.issuer = dnString(&c.issuer);
  for (const mbedtls_x509_name* n = &c.subject; n != nullptr; n = n->next) {
    if (n->oid.p && MBEDTLS_OID_CMP(MBEDTLS_OID_AT_CN, &n->oid) == 0) {
      ci.commonName = sanitizeForDisplay(std::string(reinterpret_cast<const char*>(n->val.p), n->val.len), 256);
    }
  }
  static const char hex[] = "0123456789abcdef";
  for (std::size_t i = 0; i < c.serial.len && i < 40; ++i) {
    ci.serial += hex[c.serial.p[i] >> 4];
    ci.serial += hex[c.serial.p[i] & 0xF];
  }
  ci.notBefore = iso(c.valid_from);
  ci.notAfter = iso(c.valid_to);
  ci.notBeforeUnix = toUnix(c.valid_from);
  ci.notAfterUnix = toUnix(c.valid_to);
  for (const mbedtls_x509_sequence* s = &c.subject_alt_names; s != nullptr && s->buf.p != nullptr; s = s->next) {
    int tag = s->buf.tag & MBEDTLS_ASN1_TAG_VALUE_MASK;
    if (tag == 2 && ci.dnsNames.size() < 100) {
      ci.dnsNames.push_back(sanitizeForDisplay(std::string(reinterpret_cast<const char*>(s->buf.p), s->buf.len), 256));
    } else if (tag == 7 && s->buf.len == 4 && ci.ipAddresses.size() < 100) {
      Ipv4 a{(static_cast<std::uint32_t>(s->buf.p[0]) << 24) | (s->buf.p[1] << 16) | (s->buf.p[2] << 8) | s->buf.p[3]};
      ci.ipAddresses.push_back(a.str());
    }
  }
  ci.signatureAlgorithm = mdName(c.MBEDTLS_PRIVATE(sig_md));
  ci.keyType = mbedtls_pk_get_name(&c.pk) ? mbedtls_pk_get_name(&c.pk) : "unknown";
  ci.keyBits = mbedtls_pk_get_bitlen(&c.pk);
  ci.isCa = c.MBEDTLS_PRIVATE(ca_istrue) != 0;
  ci.selfIssued = c.subject_raw.len == c.issuer_raw.len &&
                  std::memcmp(c.subject_raw.p, c.issuer_raw.p, c.subject_raw.len) == 0;
  return ci;
}

void ensurePsa() {
  static bool done = false;
  if (!done) done = psa_crypto_init() == PSA_SUCCESS;
}

int platformEntropy(void* data, unsigned char* out, size_t len, size_t* olen) {
  auto* p = static_cast<Platform*>(data);
  if (!p->randomBytes(out, len)) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
  *olen = len;
  return 0;
}

std::vector<std::string> verifyIssueIds(std::uint32_t flags) {
  struct F {
    std::uint32_t bit;
    const char* id;
  };
  static const F table[] = {
      {MBEDTLS_X509_BADCERT_NOT_TRUSTED, "not_trusted"}, {MBEDTLS_X509_BADCERT_REVOKED, "revoked"},
      {MBEDTLS_X509_BADCERT_MISSING, "missing"},         {MBEDTLS_X509_BADCERT_SKIP_VERIFY, "skip_verify"},
      {MBEDTLS_X509_BADCERT_KEY_USAGE, "key_usage"},     {MBEDTLS_X509_BADCERT_EXT_KEY_USAGE, "ext_key_usage"},
      {MBEDTLS_X509_BADCERT_BAD_MD, "bad_md"},           {MBEDTLS_X509_BADCERT_BAD_PK, "bad_pk"},
      {MBEDTLS_X509_BADCERT_BAD_KEY, "bad_key"},         {MBEDTLS_X509_BADCERT_OTHER, "other"},
  };
  std::vector<std::string> out;
  for (const auto& f : table)
    if (flags & f.bit) out.push_back(f.id);
  return out;
}

}  // namespace

std::vector<CertInfo> parseCertificateChain(const std::string& pemOrDer) {
  std::vector<CertInfo> out;
  mbedtls_x509_crt chain;
  mbedtls_x509_crt_init(&chain);
  std::string buf = pemOrDer;
  if (buf.find("-----BEGIN") != std::string::npos) buf.push_back('\0');  // PEM needs the terminator
  if (mbedtls_x509_crt_parse(&chain, reinterpret_cast<const unsigned char*>(buf.data()), buf.size()) >= 0) {
    for (const mbedtls_x509_crt* c = &chain; c != nullptr && c->raw.p != nullptr; c = c->next) out.push_back(describe(*c));
  }
  mbedtls_x509_crt_free(&chain);
  return out;
}

// ---- host name matching (RFC 6125) -------------------------------------------

namespace {

bool matchDnsName(const std::string& pattern, const std::string& host) {
  std::string p = toLowerAscii(pattern), h = toLowerAscii(host);
  if (!p.empty() && p.back() == '.') p.pop_back();
  if (!h.empty() && h.back() == '.') h.pop_back();
  if (p.empty() || h.empty()) return false;
  if (p.rfind("*.", 0) == 0) {
    // Wildcard only as the whole leftmost label, matching exactly one label,
    // and never directly under a single label ("*.com").
    std::string suffix = p.substr(1);  // ".example.com"
    if (std::count(suffix.begin(), suffix.end(), '.') < 2) return false;
    if (h.size() <= suffix.size() || h.compare(h.size() - suffix.size(), suffix.size(), suffix) != 0) return false;
    std::string label = h.substr(0, h.size() - suffix.size());
    return !label.empty() && label.find('.') == std::string::npos;
  }
  return p == h;
}

}  // namespace

bool certificateMatchesHost(const CertInfo& cert, const std::string& host) {
  if (auto ip = Ipv4::parse(host)) {
    for (const auto& a : cert.ipAddresses)
      if (a == ip->str()) return true;
    return false;
  }
  for (const auto& n : cert.dnsNames)
    if (matchDnsName(n, host)) return true;
  if (cert.dnsNames.empty() && !cert.commonName.empty()) return matchDnsName(cert.commonName, host);
  return false;
}

// ---- evaluation ------------------------------------------------------------------

void evaluateCertificate(CertReport& r, const std::string& hostForName, std::int64_t now, int expiringSoonDays) {
  r.now = now;
  r.host = hostForName;
  r.expiringSoonDays = expiringSoonDays;
  r.clockPlausible = isClockPlausible(now);
  r.daysLeft.reset();
  r.nameMatches = false;
  if (r.chain.empty()) return;
  r.nameMatches = certificateMatchesHost(r.chain.front(), hostForName);
  if (r.clockPlausible) r.daysLeft = (r.chain.front().notAfterUnix - now) / 86400;
}

std::vector<Finding> certificateFindings(const CertReport& r, const std::string& target) {
  std::vector<Finding> out;
  if (!r.handshakeOk || r.chain.empty()) return out;
  const CertInfo& leaf = r.chain.front();
  if (!r.clockPlausible) {
    out.push_back(makeFinding("clock_unreliable", {{"now", isoFromUnix(r.now)}}, target));
  } else {
    if (r.now > leaf.notAfterUnix) {
      out.push_back(makeFinding("tls_cert_expired",
                                {{"not_after", leaf.notAfter}, {"days", std::to_string((r.now - leaf.notAfterUnix) / 86400)}},
                                target));
    } else if (r.now < leaf.notBeforeUnix) {
      out.push_back(makeFinding("tls_cert_not_yet_valid", {{"not_before", leaf.notBefore}}, target));
    } else if (r.daysLeft && *r.daysLeft < r.expiringSoonDays) {
      out.push_back(makeFinding("tls_cert_expiring_soon", {{"not_after", leaf.notAfter}, {"days", std::to_string(*r.daysLeft)}},
                                target));
    }
  }
  if (!r.nameMatches) {
    std::string names;
    for (const auto& n : leaf.dnsNames) names += (names.empty() ? "" : ", ") + n;
    for (const auto& n : leaf.ipAddresses) names += (names.empty() ? "" : ", ") + n;
    if (names.empty()) names = leaf.commonName;
    out.push_back(makeFinding("tls_cert_name_mismatch", {{"host", r.host}, {"names", names}}, target));
  }
  // On a home device a self-signed certificate is expected; the untrusted chain is
  // its direct consequence, so it is not reported again. On a public server both
  // are reported: there a broken chain means visitors cannot verify the site.
  const bool homeSelfSigned = leaf.selfIssued && r.localTarget;
  bool onlyNotTrusted = !r.verifyIssues.empty();
  for (const auto& i : r.verifyIssues) onlyNotTrusted = onlyNotTrusted && i == "not_trusted";
  if (homeSelfSigned) {
    out.push_back(makeFinding("tls_cert_self_signed_local", {{"subject", leaf.subject}}, target));
  } else if (leaf.selfIssued) {
    out.push_back(makeFinding("tls_cert_self_signed", {{"subject", leaf.subject}}, target));
  }
  if (r.trust == ChainTrust::Untrusted && homeSelfSigned && onlyNotTrusted) {
    // covered by tls_cert_self_signed_local
  } else if (r.trust == ChainTrust::Untrusted) {
    std::string reason;
    for (const auto& i : r.verifyIssues) reason += (reason.empty() ? "" : ",") + i;
    out.push_back(makeFinding("tls_chain_untrusted", {{"reason", reason}}, target));
  } else if (r.trust == ChainTrust::Unchecked) {
    out.push_back(makeFinding("tls_chain_unchecked", {}, target));
  }
  for (std::size_t i = 0; i < r.chain.size(); ++i) {
    const CertInfo& c = r.chain[i];
    bool isRoot = c.selfIssued && i + 1 == r.chain.size() && r.chain.size() > 1;
    if (!isRoot && (c.signatureAlgorithm == "md5" || c.signatureAlgorithm == "sha1")) {
      out.push_back(makeFinding("tls_weak_signature", {{"algorithm", c.signatureAlgorithm}}, target, c.subject));
      break;
    }
  }
  if ((leaf.keyType == "RSA" && leaf.keyBits < 2048) || ((leaf.keyType == "EC" || leaf.keyType == "ECDSA") && leaf.keyBits < 256))
    out.push_back(makeFinding("tls_weak_key", {{"key_type", leaf.keyType}, {"bits", std::to_string(leaf.keyBits)}}, target));
  return out;
}

// ---- TLS client ------------------------------------------------------------------

struct TlsClient::Impl {
  Platform& platform;
  detail::Fd fd;
  mbedtls_entropy_context entropy;
  mbedtls_ctr_drbg_context drbg;
  mbedtls_ssl_config conf;
  mbedtls_ssl_context ssl;
  std::uint64_t deadline = 0;
  std::string detail;  // why connect() failed, for reports: mbedTLS code and handshake step, or errno

  explicit Impl(Platform& p) : platform(p) {
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_ssl_config_init(&conf);
    mbedtls_ssl_init(&ssl);
  }
  ~Impl() {
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&conf);
    mbedtls_ctr_drbg_free(&drbg);
    mbedtls_entropy_free(&entropy);
  }

  int remaining() const {
    std::uint64_t now = platform.monotonicMs();
    return now >= deadline ? 0 : static_cast<int>(deadline - now);
  }

  static int sendCb(void* ctx, const unsigned char* buf, size_t len) {
    auto* self = static_cast<Impl*>(ctx);
    ssize_t n = ::send(self->fd.get(), buf, len, detail::sendFlags());
    if (n >= 0) return static_cast<int>(n);
    if (detail::wouldBlock(errno)) return MBEDTLS_ERR_SSL_WANT_WRITE;
    return MBEDTLS_ERR_NET_SEND_FAILED_COMPAT;
  }

  static int recvCb(void* ctx, unsigned char* buf, size_t len) {
    auto* self = static_cast<Impl*>(ctx);
    ssize_t n = ::recv(self->fd.get(), buf, len, 0);
    if (n >= 0) return static_cast<int>(n);
    if (detail::wouldBlock(errno)) return MBEDTLS_ERR_SSL_WANT_READ;
    return MBEDTLS_ERR_NET_RECV_FAILED_COMPAT;
  }

  // Waits for the socket in the direction mbedTLS asked for.
  bool waitFor(int rc) {
    pollfd p{};
    p.fd = fd.get();
    p.events = rc == MBEDTLS_ERR_SSL_WANT_WRITE ? POLLOUT : POLLIN;
    int t = remaining();
    return t > 0 && ::poll(&p, 1, t) > 0;
  }

  static constexpr int MBEDTLS_ERR_NET_SEND_FAILED_COMPAT = -0x004E;
  static constexpr int MBEDTLS_ERR_NET_RECV_FAILED_COMPAT = -0x004C;
};

TlsClient::TlsClient(Platform& platform) : impl_(std::make_unique<Impl>(platform)) {}
TlsClient::~TlsClient() = default;

std::string TlsClient::connect(Ipv4 address, std::uint16_t port, const std::string& sni, int connectTimeoutMs,
                               int handshakeTimeoutMs) {
  Impl& s = *impl_;
  ensurePsa();
  mbedtls_entropy_add_source(&s.entropy, platformEntropy, &s.platform, 32, MBEDTLS_ENTROPY_SOURCE_STRONG);
  static const unsigned char pers[] = "faina-tls";
  if (mbedtls_ctr_drbg_seed(&s.drbg, mbedtls_entropy_func, &s.entropy, pers, sizeof pers - 1) != 0) return "error.tls_rng";
  if (mbedtls_ssl_config_defaults(&s.conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT) != 0)
    return "error.tls_config";
  // The peer is evaluated separately: a scanner must see bad certificates.
  mbedtls_ssl_conf_authmode(&s.conf, MBEDTLS_SSL_VERIFY_NONE);
  mbedtls_ssl_conf_rng(&s.conf, mbedtls_ctr_drbg_random, &s.drbg);
  if (mbedtls_ssl_setup(&s.ssl, &s.conf) != 0) return "error.tls_config";
  if (!sni.empty() && !Ipv4::parse(sni)) mbedtls_ssl_set_hostname(&s.ssl, sni.c_str());

  int err = 0;
  int fd = connectWithTimeout(address, port, connectTimeoutMs, &err);
  if (fd < 0) {
    s.detail = "errno " + std::to_string(err);
    return err == ECONNREFUSED ? "error.connection_refused" : "error.connect_failed";
  }
  s.fd = detail::Fd(fd);
  mbedtls_ssl_set_bio(&s.ssl, &s, Impl::sendCb, Impl::recvCb, nullptr);
  s.deadline = s.platform.monotonicMs() + static_cast<std::uint64_t>(std::max(1, handshakeTimeoutMs));
  auto step = [&s] { return " step " + std::to_string(static_cast<int>(s.ssl.MBEDTLS_PRIVATE(state))); };
  while (true) {
    int rc = mbedtls_ssl_handshake(&s.ssl);
    if (rc == 0) return {};
    if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) {
      char hex[16];
      std::snprintf(hex, sizeof hex, "-0x%04X", static_cast<unsigned>(-rc));
      s.detail = std::string("mbedtls ") + hex + step();
      return "error.tls_handshake_failed";
    }
    if (!s.waitFor(rc)) {
      s.detail = "timeout" + step();
      return "error.timeout";
    }
  }
}

std::string TlsClient::errorDetail() const { return impl_->detail; }

bool TlsClient::writeAll(const std::string& data, int timeoutMs) {
  Impl& s = *impl_;
  s.deadline = s.platform.monotonicMs() + static_cast<std::uint64_t>(std::max(1, timeoutMs));
  std::size_t off = 0;
  while (off < data.size()) {
    int rc = mbedtls_ssl_write(&s.ssl, reinterpret_cast<const unsigned char*>(data.data()) + off, data.size() - off);
    if (rc > 0) {
      off += static_cast<std::size_t>(rc);
      continue;
    }
    if ((rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) || !s.waitFor(rc)) return false;
  }
  return true;
}

std::string TlsClient::readUntil(const std::function<bool(const std::string&)>& complete, std::size_t maxBytes, int timeoutMs) {
  Impl& s = *impl_;
  s.deadline = s.platform.monotonicMs() + static_cast<std::uint64_t>(std::max(1, timeoutMs));
  std::string out;
  unsigned char buf[4096];
  while (out.size() < maxBytes) {
    int rc = mbedtls_ssl_read(&s.ssl, buf, std::min(sizeof buf, maxBytes - out.size()));
    if (rc > 0) {
      out.append(reinterpret_cast<const char*>(buf), static_cast<std::size_t>(rc));
      if (complete && complete(out)) break;
      continue;
    }
    if (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE ||
        rc == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
      if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) continue;
      if (!s.waitFor(rc)) break;
      continue;
    }
    break;  // EOF, close_notify or error
  }
  return out;
}

std::vector<std::string> TlsClient::peerChainDer() const {
  std::vector<std::string> out;
  const mbedtls_x509_crt* c = mbedtls_ssl_get_peer_cert(&impl_->ssl);
  for (; c != nullptr && c->raw.p != nullptr && out.size() < 10; c = c->next)
    out.emplace_back(reinterpret_cast<const char*>(c->raw.p), c->raw.len);
  return out;
}

std::string TlsClient::version() const { return mbedtls_ssl_get_version(&impl_->ssl); }

std::string TlsClient::cipherSuite() const {
  const char* c = mbedtls_ssl_get_ciphersuite(&impl_->ssl);
  return c ? c : "";
}

// ---- inspection --------------------------------------------------------------------

namespace {

void verifyChain(CertReport& r, const std::vector<std::string>& der, const std::string& caBundlePath) {
  if (caBundlePath.empty()) {
    r.trust = ChainTrust::Unchecked;
    return;
  }
  std::ifstream in(caBundlePath, std::ios::binary);
  if (!in) {
    r.trust = ChainTrust::Unchecked;
    r.verifyIssues.push_back("ca_bundle_unreadable");
    return;
  }
  std::stringstream ss;
  ss << in.rdbuf();
  std::string bundle = ss.str();
  bundle.push_back('\0');
  mbedtls_x509_crt ca, chain;
  mbedtls_x509_crt_init(&ca);
  mbedtls_x509_crt_init(&chain);
  int parsed = mbedtls_x509_crt_parse(&ca, reinterpret_cast<const unsigned char*>(bundle.data()), bundle.size());
  for (const auto& d : der)
    mbedtls_x509_crt_parse_der(&chain, reinterpret_cast<const unsigned char*>(d.data()), d.size());
  if (parsed < 0 || ca.raw.p == nullptr) {
    r.trust = ChainTrust::Unchecked;
    r.verifyIssues.push_back("ca_bundle_unreadable");
  } else {
    std::uint32_t flags = 0;
    mbedtls_x509_crt_verify(&chain, &ca, nullptr, nullptr, &flags, nullptr, nullptr);
    // Time validity is judged by us with a clock-plausibility check, and the
    // name by certificateMatchesHost(): mask both out here.
    flags &= ~static_cast<std::uint32_t>(MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE |
                                         MBEDTLS_X509_BADCERT_CN_MISMATCH);
    r.trust = flags == 0 ? ChainTrust::Trusted : ChainTrust::Untrusted;
    r.verifyIssues = verifyIssueIds(flags);
  }
  mbedtls_x509_crt_free(&chain);
  mbedtls_x509_crt_free(&ca);
}

}  // namespace

CertReport inspectCertificate(Platform& platform, Ipv4 address, std::uint16_t port, const std::string& hostForName,
                              const std::string& sni, const TlsCertOptions& options) {
  CertReport r;
  r.address = address;
  r.localTarget = isLocalScope(classify(address));
  TlsClient client(platform);
  std::string err = client.connect(address, port, sni, options.connectTimeoutMs, options.handshakeTimeoutMs);
  auto der = client.peerChainDer();
  if (!err.empty() && der.empty()) {
    r.error = err;
    r.errorDetail = client.errorDetail();
    r.now = platform.wallClockUnix();
    r.clockPlausible = isClockPlausible(r.now);
    return r;
  }
  r.handshakeOk = true;
  r.negotiatedVersion = sanitizeForDisplay(client.version(), 32);
  r.cipherSuite = sanitizeForDisplay(client.cipherSuite(), 96);
  for (const auto& d : der) {
    auto parsed = parseCertificateChain(d);
    if (!parsed.empty()) r.chain.push_back(parsed.front());
  }
  verifyChain(r, der, options.caBundlePath);
  evaluateCertificate(r, hostForName, platform.wallClockUnix(), options.expiringSoonDays);
  return r;
}

std::string tlsLibraryVersion() { return MBEDTLS_VERSION_STRING; }

CaBundleInfo inspectCaBundle(const std::string& path) {
  CaBundleInfo info;
  std::ifstream in(path, std::ios::binary);
  if (!in) return info;
  std::stringstream ss;
  ss << in.rdbuf();
  std::string bundle = ss.str();
  bundle.push_back('\0');
  mbedtls_x509_crt ca;
  mbedtls_x509_crt_init(&ca);
  int rc = mbedtls_x509_crt_parse(&ca, reinterpret_cast<const unsigned char*>(bundle.data()), bundle.size());
  if (rc >= 0) {
    info.readable = true;
    info.failed = static_cast<std::size_t>(rc);
    for (const mbedtls_x509_crt* c = &ca; c != nullptr && c->raw.p != nullptr; c = c->next) ++info.certificates;
  }
  mbedtls_x509_crt_free(&ca);
  return info;
}

}  // namespace faina
