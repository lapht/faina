// SPDX-License-Identifier: GPL-3.0-or-later
// Generates throwaway certificates for the loopback integration tests, so no
// private key is ever committed. Usage: faina-testcert <output-dir>
//
//   ca.crt / ca.key              test CA
//   good.crt / good.key          localhost + 127.0.0.1, signed by the CA, valid until 2125
//   expired.crt / expired.key    self-signed localhost, valid 2020-01-01 .. 2021-01-01
//   wrongname.crt / wrongname.key  other.example, signed by the CA
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecp.h>
#include <mbedtls/entropy.h>
#include <mbedtls/oid.h>
#include <mbedtls/pk.h>
#include <mbedtls/version.h>
#include <mbedtls/x509_crt.h>
#if MBEDTLS_VERSION_MAJOR >= 3
#include <psa/crypto.h>
#else
#include <mbedtls/bignum.h>
#endif

#include <cstdio>
#include <fstream>
#include <string>

namespace {

mbedtls_entropy_context g_entropy;
mbedtls_ctr_drbg_context g_drbg;

bool genKey(mbedtls_pk_context& pk) {
  mbedtls_pk_init(&pk);
  if (mbedtls_pk_setup(&pk, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) != 0) return false;
  return mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(pk), mbedtls_ctr_drbg_random, &g_drbg) == 0;
}

bool writeFile(const std::string& path, const std::string& data) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  return static_cast<bool>(f << data);
}

std::string keyPem(mbedtls_pk_context& pk) {
  unsigned char buf[4096] = {};
  if (mbedtls_pk_write_key_pem(&pk, buf, sizeof buf) != 0) return {};
  return reinterpret_cast<char*>(buf);
}

// DER for subjectAltName: SEQUENCE { [2] dns, [7] ip }
std::string sanDer(const std::string& dns, const unsigned char* ip4) {
  std::string inner;
  inner += static_cast<char>(0x82);
  inner += static_cast<char>(dns.size());
  inner += dns;
  if (ip4) {
    inner += static_cast<char>(0x87);
    inner += static_cast<char>(4);
    inner.append(reinterpret_cast<const char*>(ip4), 4);
  }
  std::string out;
  out += static_cast<char>(0x30);
  out += static_cast<char>(inner.size());
  return out + inner;
}

struct Spec {
  std::string subject, issuer, notBefore, notAfter, dns;
  bool withIp = false;
  bool isCa = false;
  int serial = 1;
};

std::string makeCert(const Spec& s, mbedtls_pk_context& subjectKey, mbedtls_pk_context& issuerKey) {
  mbedtls_x509write_cert crt;
  mbedtls_x509write_crt_init(&crt);
  mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
  mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
  mbedtls_x509write_crt_set_subject_key(&crt, &subjectKey);
  mbedtls_x509write_crt_set_issuer_key(&crt, &issuerKey);
  mbedtls_x509write_crt_set_subject_name(&crt, s.subject.c_str());
  mbedtls_x509write_crt_set_issuer_name(&crt, s.issuer.c_str());
  mbedtls_x509write_crt_set_validity(&crt, s.notBefore.c_str(), s.notAfter.c_str());
#if MBEDTLS_VERSION_MAJOR >= 3
  unsigned char serial[1] = {static_cast<unsigned char>(s.serial)};
  mbedtls_x509write_crt_set_serial_raw(&crt, serial, 1);
#else
  mbedtls_mpi serial;
  mbedtls_mpi_init(&serial);
  mbedtls_mpi_lset(&serial, s.serial);
  mbedtls_x509write_crt_set_serial(&crt, &serial);
  mbedtls_mpi_free(&serial);
#endif
  mbedtls_x509write_crt_set_basic_constraints(&crt, s.isCa ? 1 : 0, s.isCa ? 0 : -1);
  if (s.isCa) {
    mbedtls_x509write_crt_set_key_usage(&crt, MBEDTLS_X509_KU_KEY_CERT_SIGN | MBEDTLS_X509_KU_CRL_SIGN);
  }
  if (!s.dns.empty()) {
    const unsigned char loop[4] = {127, 0, 0, 1};
    std::string san = sanDer(s.dns, s.withIp ? loop : nullptr);
    mbedtls_x509write_crt_set_extension(&crt, MBEDTLS_OID_SUBJECT_ALT_NAME, MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME), 0,
                                        reinterpret_cast<const unsigned char*>(san.data()), san.size());
  }
  unsigned char buf[4096] = {};
  int rc = mbedtls_x509write_crt_pem(&crt, buf, sizeof buf, mbedtls_ctr_drbg_random, &g_drbg);
  mbedtls_x509write_crt_free(&crt);
  return rc == 0 ? std::string(reinterpret_cast<char*>(buf)) : std::string();
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: faina-testcert <dir>\n");
    return 2;
  }
  std::string dir = argv[1];
#if MBEDTLS_VERSION_MAJOR >= 3
  psa_crypto_init();
#endif
  mbedtls_entropy_init(&g_entropy);
  mbedtls_ctr_drbg_init(&g_drbg);
  const char pers[] = "faina-testcert";
  if (mbedtls_ctr_drbg_seed(&g_drbg, mbedtls_entropy_func, &g_entropy, reinterpret_cast<const unsigned char*>(pers),
                            sizeof pers - 1) != 0)
    return 1;

  mbedtls_pk_context ca, good, expired, wrong;
  if (!genKey(ca) || !genKey(good) || !genKey(expired) || !genKey(wrong)) return 1;

  const std::string caName = "CN=Faina Test CA,O=Faina tests";
  std::string caPem = makeCert({caName, caName, "20200101000000", "21250101000000", "", false, true, 1}, ca, ca);
  std::string goodPem =
      makeCert({"CN=localhost,O=Faina tests", caName, "20200101000000", "21250101000000", "localhost", true, false, 2}, good, ca);
  std::string expiredPem = makeCert(
      {"CN=localhost,O=Faina tests expired", "CN=localhost,O=Faina tests expired", "20200101000000", "20210101000000",
       "localhost", true, false, 3},
      expired, expired);
  std::string wrongPem =
      makeCert({"CN=other.example,O=Faina tests", caName, "20200101000000", "21250101000000", "other.example", false, false, 4},
               wrong, ca);
  if (caPem.empty() || goodPem.empty() || expiredPem.empty() || wrongPem.empty()) return 1;

  bool ok = writeFile(dir + "/ca.crt", caPem) && writeFile(dir + "/ca.key", keyPem(ca)) &&
            writeFile(dir + "/good.crt", goodPem + caPem) && writeFile(dir + "/good.key", keyPem(good)) &&
            writeFile(dir + "/expired.crt", expiredPem) && writeFile(dir + "/expired.key", keyPem(expired)) &&
            writeFile(dir + "/wrongname.crt", wrongPem + caPem) && writeFile(dir + "/wrongname.key", keyPem(wrong));
  for (auto* k : {&ca, &good, &expired, &wrong}) mbedtls_pk_free(k);
  mbedtls_ctr_drbg_free(&g_drbg);
  mbedtls_entropy_free(&g_entropy);
  return ok ? 0 : 1;
}
