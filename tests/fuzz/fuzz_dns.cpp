// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/parsers.hpp"
#include "faina/text.hpp"

extern "C" int LLVMFuzzerTestOneInput(const unsigned char* data, size_t size) {
  if (auto m = faina::parseDnsMessage(data, size))
    for (const auto& r : m->records) {
      (void)faina::sanitizeForDisplay(r.name + r.target, 128);
      for (const auto& t : r.txt)
        if (auto e = faina::parseTxtEntry(t)) (void)faina::sanitizeForDisplay(e->key + "=" + e->value, 300);
    }
  return 0;
}
