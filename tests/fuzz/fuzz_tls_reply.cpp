// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/parsers.hpp"

extern "C" int LLVMFuzzerTestOneInput(const unsigned char* data, size_t size) {
  (void)faina::parseTlsReply(data, size);
  return 0;
}
