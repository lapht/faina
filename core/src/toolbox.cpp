// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/toolbox.hpp"

#include <mbedtls/md.h>

#include <nlohmann/json.hpp>

#include "faina/text.hpp"

namespace faina::toolbox {

const std::vector<std::string>& hashAlgorithms() {
  static const std::vector<std::string> algs = {"md5", "sha1", "sha256", "sha512"};
  return algs;
}

Result<std::string> hash(const std::string& algorithm, const std::string& data) {
  mbedtls_md_type_t t;
  std::string a = toLowerAscii(algorithm);
  if (a == "md5") t = MBEDTLS_MD_MD5;
  else if (a == "sha1") t = MBEDTLS_MD_SHA1;
  else if (a == "sha256") t = MBEDTLS_MD_SHA256;
  else if (a == "sha512") t = MBEDTLS_MD_SHA512;
  else return Result<std::string>::fail("error.unknown_hash", {{"algorithm", sanitizeForDisplay(algorithm, 32)}});
  if (data.size() > kMaxInput) return Result<std::string>::fail("error.input_too_large");
  const mbedtls_md_info_t* info = mbedtls_md_info_from_type(t);
  if (!info) return Result<std::string>::fail("error.unknown_hash", {{"algorithm", a}});
  unsigned char out[64];
  if (mbedtls_md(info, reinterpret_cast<const unsigned char*>(data.data()), data.size(), out) != 0)
    return Result<std::string>::fail("error.hash_failed");
  return hexEncode(std::string(reinterpret_cast<const char*>(out), mbedtls_md_get_size(info)));
}

std::string base64Encode(const std::string& data, bool urlSafe) {
  const char* std64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const char* url64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  const char* tbl = urlSafe ? url64 : std64;
  std::string out;
  out.reserve((data.size() + 2) / 3 * 4);
  std::size_t i = 0;
  for (; i + 2 < data.size(); i += 3) {
    unsigned v = (static_cast<unsigned char>(data[i]) << 16) | (static_cast<unsigned char>(data[i + 1]) << 8) |
                 static_cast<unsigned char>(data[i + 2]);
    out += tbl[(v >> 18) & 63];
    out += tbl[(v >> 12) & 63];
    out += tbl[(v >> 6) & 63];
    out += tbl[v & 63];
  }
  std::size_t rest = data.size() - i;
  if (rest > 0) {
    unsigned v = static_cast<unsigned char>(data[i]) << 16;
    if (rest == 2) v |= static_cast<unsigned char>(data[i + 1]) << 8;
    out += tbl[(v >> 18) & 63];
    out += tbl[(v >> 12) & 63];
    if (rest == 2) out += tbl[(v >> 6) & 63];
    if (!urlSafe) out.append(rest == 1 ? "==" : "=");
  }
  return out;
}

Result<std::string> base64Decode(const std::string& text) {
  if (text.size() > kMaxInput * 2) return Result<std::string>::fail("error.input_too_large");
  std::string out;
  unsigned acc = 0;
  int bits = 0;
  std::size_t pad = 0, symbols = 0;
  for (char c : text) {
    int v;
    if (c >= 'A' && c <= 'Z') v = c - 'A';
    else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
    else if (c >= '0' && c <= '9') v = c - '0' + 52;
    else if (c == '+' || c == '-') v = 62;
    else if (c == '/' || c == '_') v = 63;
    else if (c == '=') {
      ++pad;
      continue;
    } else if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
    else return Result<std::string>::fail("error.base64_invalid");
    if (pad > 0) return Result<std::string>::fail("error.base64_invalid");  // data after padding
    ++symbols;
    acc = (acc << 6) | static_cast<unsigned>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out += static_cast<char>((acc >> bits) & 0xFF);
    }
  }
  if (symbols % 4 == 1 || pad > 2) return Result<std::string>::fail("error.base64_invalid");
  return out;
}

std::string hexEncode(const std::string& data) {
  static const char* h = "0123456789abcdef";
  std::string out;
  out.reserve(data.size() * 2);
  for (unsigned char c : data) {
    out += h[c >> 4];
    out += h[c & 15];
  }
  return out;
}

static int nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

Result<std::string> hexDecode(const std::string& text) {
  std::string clean;
  std::string t = text;
  if (t.size() >= 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) t = t.substr(2);
  for (char c : t) {
    if (c == ' ' || c == ':' || c == '\n' || c == '\r' || c == '\t') continue;
    if (nibble(c) < 0) return Result<std::string>::fail("error.hex_invalid");
    clean += c;
  }
  if (clean.size() % 2 != 0) return Result<std::string>::fail("error.hex_odd_length");
  if (clean.size() > kMaxInput * 2) return Result<std::string>::fail("error.input_too_large");
  std::string out;
  for (std::size_t i = 0; i < clean.size(); i += 2) out += static_cast<char>(nibble(clean[i]) * 16 + nibble(clean[i + 1]));
  return out;
}

std::string urlEncode(const std::string& data) {
  static const char* h = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : data) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
      out += static_cast<char>(c);
    } else {
      out += '%';
      out += h[c >> 4];
      out += h[c & 15];
    }
  }
  return out;
}

Result<std::string> urlDecode(const std::string& text, bool plusAsSpace) {
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (c == '%') {
      if (i + 2 >= text.size() || nibble(text[i + 1]) < 0 || nibble(text[i + 2]) < 0)
        return Result<std::string>::fail("error.url_invalid");
      out += static_cast<char>(nibble(text[i + 1]) * 16 + nibble(text[i + 2]));
      i += 2;
    } else if (c == '+' && plusAsSpace) {
      out += ' ';
    } else {
      out += c;
    }
  }
  return out;
}

namespace {

// Rejects JSON nested deeper than `maxDepth` before handing it to the
// recursive parser.
bool depthOk(const std::string& s, int maxDepth) {
  int depth = 0;
  bool inStr = false, esc = false;
  for (char c : s) {
    if (inStr) {
      if (esc) esc = false;
      else if (c == '\\') esc = true;
      else if (c == '"') inStr = false;
      continue;
    }
    if (c == '"') inStr = true;
    else if (c == '{' || c == '[') {
      if (++depth > maxDepth) return false;
    } else if (c == '}' || c == ']') --depth;
  }
  return true;
}

}  // namespace

Result<JwtDecoded> decodeJwt(const std::string& tokenIn) {
  using R = Result<JwtDecoded>;
  std::string token = trim(tokenIn);
  if (startsWithIcase(token, "bearer ")) token = trim(token.substr(7));
  if (token.size() > 64 * 1024) return R::fail("error.input_too_large");
  std::size_t d1 = token.find('.');
  std::size_t d2 = d1 == std::string::npos ? d1 : token.find('.', d1 + 1);
  if (d1 == std::string::npos || d2 == std::string::npos || token.find('.', d2 + 1) != std::string::npos)
    return R::fail("error.jwt_format");
  auto header = base64Decode(token.substr(0, d1));
  auto payload = base64Decode(token.substr(d1 + 1, d2 - d1 - 1));
  if (!header || !payload) return R::fail("error.jwt_base64");
  if (!depthOk(*header, 32) || !depthOk(*payload, 32)) return R::fail("error.jwt_json");
  auto hj = nlohmann::json::parse(*header, nullptr, false);
  auto pj = nlohmann::json::parse(*payload, nullptr, false);
  if (hj.is_discarded() || pj.is_discarded() || !hj.is_object()) return R::fail("error.jwt_json");
  JwtDecoded out;
  out.headerJson = hj.dump(2, ' ', true, nlohmann::json::error_handler_t::replace);
  out.payloadJson = pj.dump(2, ' ', true, nlohmann::json::error_handler_t::replace);
  out.hasSignature = d2 + 1 < token.size();
  if (hj.contains("alg") && hj["alg"].is_string()) out.algorithm = sanitizeForDisplay(hj["alg"].get<std::string>(), 32);
  out.notes.push_back({"note.jwt_not_verified", {}});
  if (iequals(out.algorithm, "none") || !out.hasSignature) out.notes.push_back({"note.jwt_alg_none", {}});
  if (out.algorithm.size() >= 2 && iequals(out.algorithm.substr(0, 2), "HS"))
    out.notes.push_back({"note.jwt_hmac", {{"alg", out.algorithm}}});
  if (pj.is_object() && pj.contains("exp") && pj["exp"].is_number_integer())
    out.notes.push_back({"note.jwt_exp", {{"exp", std::to_string(pj["exp"].get<long long>())}}});
  return out;
}

}  // namespace faina::toolbox
