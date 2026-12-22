// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "faina/text.hpp"

using namespace faina;

TEST(Sanitize, EscapesControlAndDangerousCharacters) {
  EXPECT_EQ(sanitizeForDisplay("SSH-2.0-OpenSSH_9.6\r\n"), "SSH-2.0-OpenSSH_9.6\\r\\n");
  EXPECT_EQ(sanitizeForDisplay(std::string("\x1b[31mred", 8)), "\\x1b[31mred");
  EXPECT_EQ(sanitizeForDisplay(std::string("a\0b", 3)), "a\\x00b");
  EXPECT_EQ(sanitizeForDisplay("\x7f"), "\\x7f");
  EXPECT_EQ(sanitizeForDisplay("back\\slash"), "back\\\\slash");
  // Valid UTF-8 is kept.
  EXPECT_EQ(sanitizeForDisplay("caff\xc3\xa8"), "caff\xc3\xa8");
  // U+202E RIGHT-TO-LEFT OVERRIDE and C1 control U+0085 are escaped.
  EXPECT_EQ(sanitizeForDisplay("x\xe2\x80\xaey"), "x\\u202ey");
  EXPECT_EQ(sanitizeForDisplay("\xc2\x85"), "\\u0085");
  // Invalid and overlong sequences.
  EXPECT_EQ(sanitizeForDisplay("\xff"), "\\xff");
  EXPECT_EQ(sanitizeForDisplay("\xc0\xaf"), "\\xc0\\xaf");
  EXPECT_EQ(sanitizeForDisplay("\xe2\x80"), "\\xe2\\x80");
  EXPECT_EQ(sanitizeForDisplay("\xed\xa0\x80"), "\\ud800");  // surrogate
}

TEST(Sanitize, Truncates) {
  std::string s(1000, 'a');
  std::string out = sanitizeForDisplay(s, 10);
  EXPECT_EQ(out, "aaaaaaaaaa...");
}

TEST(Text, Helpers) {
  EXPECT_EQ(trim("  a b \r\n"), "a b");
  EXPECT_TRUE(startsWithIcase("Server: x", "server:"));
  EXPECT_FALSE(startsWithIcase("Se", "server"));
  EXPECT_TRUE(iequals("ABC", "abc"));
  auto lines = splitLines("a\r\nb\n\nc");
  ASSERT_EQ(lines.size(), 4u);
  EXPECT_EQ(lines[0], "a");
  EXPECT_EQ(lines[2], "");
  EXPECT_EQ(lines[3], "c");
  unsigned long v = 0;
  EXPECT_TRUE(parseUint("65535", 65535, v));
  EXPECT_EQ(v, 65535u);
  EXPECT_FALSE(parseUint("65536", 65535, v));
  EXPECT_FALSE(parseUint("-1", 65535, v));
  EXPECT_FALSE(parseUint("", 65535, v));
  EXPECT_FALSE(parseUint("99999999999999999999", ~0ul, v));
}
