// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "faina/toolbox.hpp"

using namespace faina::toolbox;

TEST(Toolbox, HashVectors) {
  // FIPS 180-2 / RFC 1321 test vectors for "abc".
  EXPECT_EQ(*hash("md5", "abc"), "900150983cd24fb0d6963f7d28e17f72");
  EXPECT_EQ(*hash("sha1", "abc"), "a9993e364706816aba3e25717850c26c9cd0d89d");
  EXPECT_EQ(*hash("SHA256", "abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  EXPECT_EQ(hash("sha512", "abc")->substr(0, 16), "ddaf35a193617aba");
  EXPECT_EQ(hash("crc32", "abc").error().id, "error.unknown_hash");
}

TEST(Toolbox, Base64) {
  // RFC 4648 section 10.
  const char* vec[][2] = {{"", ""}, {"f", "Zg=="}, {"fo", "Zm8="}, {"foo", "Zm9v"}, {"foob", "Zm9vYg=="}, {"fooba", "Zm9vYmE="}, {"foobar", "Zm9vYmFy"}};
  for (auto& v : vec) {
    EXPECT_EQ(base64Encode(v[0]), v[1]);
    EXPECT_EQ(*base64Decode(v[1]), v[0]);
  }
  EXPECT_EQ(base64Encode("\xfb\xff", true), "-_8");
  EXPECT_EQ(*base64Decode("-_8"), "\xfb\xff");
  EXPECT_EQ(*base64Decode("Zm9v\nYmFy"), "foobar");
  EXPECT_FALSE(base64Decode("Zm9v!"));
  EXPECT_FALSE(base64Decode("Z"));
  EXPECT_FALSE(base64Decode("Zg==Zg"));
}

TEST(Toolbox, HexAndUrl) {
  EXPECT_EQ(hexEncode(std::string("hi\0", 3)), "686900");
  EXPECT_EQ(*hexDecode("68:69"), "hi");
  EXPECT_EQ(*hexDecode("0x6869"), "hi");
  EXPECT_EQ(hexDecode("686").error().id, "error.hex_odd_length");
  EXPECT_EQ(hexDecode("zz").error().id, "error.hex_invalid");
  EXPECT_EQ(urlEncode("a b&c/~"), "a%20b%26c%2F~");
  EXPECT_EQ(*urlDecode("a%20b%26c+d"), "a b&c d");
  EXPECT_EQ(*urlDecode("a+b", false), "a+b");
  EXPECT_FALSE(urlDecode("%"));
  EXPECT_FALSE(urlDecode("%2"));
  EXPECT_FALSE(urlDecode("%zz"));
}

TEST(Toolbox, JwtDecodeIsNotVerify) {
  // {"alg":"HS256","typ":"JWT"} . {"sub":"1234567890","name":"John Doe","iat":1516239022}
  std::string t =
      "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJzdWIiOiIxMjM0NTY3ODkwIiwibmFtZSI6IkpvaG4gRG9lIiwiaWF0IjoxNTE2MjM5MDIyfQ."
      "SflKxwRJSMeKKF2QT4fwpMeJf36POk6yJV_adQssw5c";
  auto r = decodeJwt(t);
  ASSERT_TRUE(r);
  EXPECT_EQ(r->algorithm, "HS256");
  EXPECT_TRUE(r->hasSignature);
  EXPECT_NE(r->payloadJson.find("John Doe"), std::string::npos);
  ASSERT_FALSE(r->notes.empty());
  EXPECT_EQ(r->notes[0].id, "note.jwt_not_verified");
  auto none = decodeJwt("eyJhbGciOiJub25lIn0.eyJhIjoxfQ.");
  ASSERT_TRUE(none);
  bool flagged = false;
  for (auto& n : none->notes) flagged |= n.id == "note.jwt_alg_none";
  EXPECT_TRUE(flagged);
  EXPECT_EQ(decodeJwt("abc").error().id, "error.jwt_format");
  EXPECT_EQ(decodeJwt("a.b.c.d").error().id, "error.jwt_format");
  EXPECT_EQ(decodeJwt("!!.e30.").error().id, "error.jwt_base64");
  EXPECT_EQ(decodeJwt("bm90anNvbg.e30.").error().id, "error.jwt_json");
  // Deep nesting is rejected before parsing.
  std::string deep = base64Encode(std::string(100, '[') + std::string(100, ']'), true);
  EXPECT_EQ(decodeJwt("e30." + deep + ".").error().id, "error.jwt_json");
}
