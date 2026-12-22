// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Offline toolbox: hashes, encodings, JWT decoding. Nothing here touches the network.

#include <string>
#include <vector>

#include "faina/message.hpp"

namespace faina::toolbox {

constexpr std::size_t kMaxInput = 1024 * 1024;

// algorithm: "md5", "sha1", "sha256", "sha512". Returns lowercase hex.
Result<std::string> hash(const std::string& algorithm, const std::string& data);
const std::vector<std::string>& hashAlgorithms();

std::string base64Encode(const std::string& data, bool urlSafe = false);
// Accepts standard and URL-safe alphabets, with or without padding.
Result<std::string> base64Decode(const std::string& text);

std::string hexEncode(const std::string& data);
Result<std::string> hexDecode(const std::string& text);  // ignores spaces and ':'

std::string urlEncode(const std::string& data);  // RFC 3986 unreserved kept
Result<std::string> urlDecode(const std::string& text, bool plusAsSpace = true);

struct JwtDecoded {
  std::string headerJson;   // pretty-printed
  std::string payloadJson;  // pretty-printed
  std::string algorithm;    // "alg" from the header (sanitized)
  bool hasSignature = false;
  std::vector<Message> notes;  // always includes note.jwt_not_verified
};

// Decodes (does not verify!) a compact JWS. Errors: error.jwt_format, error.jwt_base64, error.jwt_json.
Result<JwtDecoded> decodeJwt(const std::string& token);

}  // namespace faina::toolbox
