// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstring>
#include <string>

#include "faina/i18n.hpp"
#include "faina/text.hpp"

extern "C" int LLVMFuzzerTestOneInput(const unsigned char* data, size_t size) {
  std::string_view s(reinterpret_cast<const char*>(data), size);
  std::string out = faina::sanitizeForDisplay(s, 256);
  // Output must never contain raw control bytes.
  for (unsigned char c : out)
    if (c < 0x20 || c == 0x7F) __builtin_trap();
  std::vector<std::string> names;
  (void)faina::i18n::placeholders(std::string(s), names);
  (void)faina::i18n::format(std::string(s), {{"a", "1"}, {"port", "23"}});
  (void)faina::splitLines(s);
  return 0;
}
