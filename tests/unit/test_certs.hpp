// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Certificates generated while the tests run (no private key in the repository) and a
// one-connection-at-a-time TLS server on 127.0.0.1 that presents them (#30).
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecp.h>
#include <mbedtls/entropy.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#include <memory>
#include <mutex>
#include <string>

#include "fake_server.hpp"

namespace faina::test {

class CertFactory {
 public:
  CertFactory() {
    psa_crypto_init();
    mbedtls_entropy_init(&entropy_);
    mbedtls_ctr_drbg_init(&drbg_);
    const char pers[] = "faina-unit-certs";
    mbedtls_ctr_drbg_seed(&drbg_, mbedtls_entropy_func, &entropy_, reinterpret_cast<const unsigned char*>(pers), sizeof pers - 1);
  }
  ~CertFactory() {
    mbedtls_ctr_drbg_free(&drbg_);
    mbedtls_entropy_free(&entropy_);
  }

  struct Key {
    std::shared_ptr<mbedtls_pk_context> pk;
    std::string pem() const {
      unsigned char buf[4096] = {};
      mbedtls_pk_write_key_pem(pk.get(), buf, sizeof buf);
      return reinterpret_cast<char*>(buf);
    }
  };

  Key key() {
    Key k;
    k.pk = std::shared_ptr<mbedtls_pk_context>(new mbedtls_pk_context, [](mbedtls_pk_context* p) {
      mbedtls_pk_free(p);
      delete p;
    });
    mbedtls_pk_init(k.pk.get());
    mbedtls_pk_setup(k.pk.get(), mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
    mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(*k.pk), mbedtls_ctr_drbg_random, &drbg_);
    return k;
  }

  // PEM certificate for `subject`, signed by `issuerKey` under the name `issuer`.
  std::string cert(const std::string& subject, const Key& subjectKey, const std::string& issuer, const Key& issuerKey, int serial,
                   const std::string& notBefore = "20250101000000", const std::string& notAfter = "21250101000000") {
    mbedtls_x509write_cert c;
    mbedtls_x509write_crt_init(&c);
    mbedtls_x509write_crt_set_version(&c, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&c, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&c, subjectKey.pk.get());
    mbedtls_x509write_crt_set_issuer_key(&c, issuerKey.pk.get());
    mbedtls_x509write_crt_set_subject_name(&c, subject.c_str());
    mbedtls_x509write_crt_set_issuer_name(&c, issuer.c_str());
    mbedtls_x509write_crt_set_validity(&c, notBefore.c_str(), notAfter.c_str());
    unsigned char sn[2] = {static_cast<unsigned char>(serial >> 8), static_cast<unsigned char>(serial)};
    mbedtls_x509write_crt_set_serial_raw(&c, sn, 2);
    unsigned char buf[4096] = {};
    int rc = mbedtls_x509write_crt_pem(&c, buf, sizeof buf, mbedtls_ctr_drbg_random, &drbg_);
    mbedtls_x509write_crt_free(&c);
    return rc == 0 ? std::string(reinterpret_cast<char*>(buf)) : std::string();
  }

  mbedtls_ctr_drbg_context* drbg() { return &drbg_; }

 private:
  mbedtls_entropy_context entropy_;
  mbedtls_ctr_drbg_context drbg_;
};

// Serves TLS with the current certificate and key; setIdentity() swaps them (a
// renewal, a new key, another issuer...). Handshake only, then closes.
class FakeTlsServer {
 public:
  FakeTlsServer(CertFactory& f, std::string certPem, std::string keyPem)
      : factory_(f), cert_(std::move(certPem)), key_(std::move(keyPem)), tcp_([this](int fd) { serve(fd); }) {}

  std::uint16_t port() const { return tcp_.port(); }
  void setIdentity(std::string certPem, std::string keyPem) {
    std::lock_guard<std::mutex> lock(mu_);
    cert_ = std::move(certPem);
    key_ = std::move(keyPem);
  }

 private:
  void serve(int fd) {
    std::string certPem, keyPem;
    {
      std::lock_guard<std::mutex> lock(mu_);
      certPem = cert_;
      keyPem = key_;
    }
    mbedtls_x509_crt crt;
    mbedtls_pk_context pk;
    mbedtls_ssl_config conf;
    mbedtls_ssl_context ssl;
    mbedtls_x509_crt_init(&crt);
    mbedtls_pk_init(&pk);
    mbedtls_ssl_config_init(&conf);
    mbedtls_ssl_init(&ssl);
    bool ok = mbedtls_x509_crt_parse(&crt, reinterpret_cast<const unsigned char*>(certPem.c_str()), certPem.size() + 1) == 0 &&
              mbedtls_pk_parse_key(&pk, reinterpret_cast<const unsigned char*>(keyPem.c_str()), keyPem.size() + 1, nullptr, 0,
                                   mbedtls_ctr_drbg_random, factory_.drbg()) == 0 &&
              mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT) == 0;
    if (ok) {
      mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, factory_.drbg());
      ok = mbedtls_ssl_conf_own_cert(&conf, &crt, &pk) == 0 && mbedtls_ssl_setup(&ssl, &conf) == 0;
    }
    if (ok) {
      mbedtls_ssl_set_bio(&ssl, &fd, sendCb, recvCb, nullptr);
      int rc;
      for (int i = 0; i < 1000 && (rc = mbedtls_ssl_handshake(&ssl)) != 0; ++i)
        if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) break;
      mbedtls_ssl_close_notify(&ssl);
    }
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&conf);
    mbedtls_pk_free(&pk);
    mbedtls_x509_crt_free(&crt);
  }
  static int sendCb(void* ctx, const unsigned char* buf, size_t len) {
    ssize_t n = ::send(*static_cast<int*>(ctx), buf, len, MSG_NOSIGNAL);
    return n < 0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : static_cast<int>(n);
  }
  static int recvCb(void* ctx, unsigned char* buf, size_t len) {
    int fd = *static_cast<int*>(ctx);
    pollfd p{fd, POLLIN, 0};
    if (::poll(&p, 1, 3000) <= 0) return MBEDTLS_ERR_SSL_TIMEOUT;
    ssize_t n = ::recv(fd, buf, len, 0);
    return n <= 0 ? MBEDTLS_ERR_SSL_CONN_EOF : static_cast<int>(n);
  }

  CertFactory& factory_;
  std::mutex mu_;
  std::string cert_, key_;
  FakeTcpServer tcp_;
};

}  // namespace faina::test
