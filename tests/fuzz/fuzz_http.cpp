// SPDX-License-Identifier: GPL-3.0-or-later
#include <string_view>

#include "faina/http.hpp"
#include "faina/parsers.hpp"

extern "C" int LLVMFuzzerTestOneInput(const unsigned char* data, size_t size) {
  std::string_view s(reinterpret_cast<const char*>(data), size);
  (void)faina::httpHeadComplete(s);
  if (auto h = faina::parseHttpHead(s)) {
    faina::HttpTarget t;
    t.tls = size % 2 == 0;
    (void)faina::analyzeHttpHead(*h, t);
  }
  return 0;
}
