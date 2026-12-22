// SPDX-License-Identifier: GPL-3.0-or-later
// Certificates come from the server under test: parse and describe them.
#include <string>

#include "faina/tls.hpp"

extern "C" int LLVMFuzzerTestOneInput(const unsigned char* data, size_t size) {
  std::string s(reinterpret_cast<const char*>(data), size);
  for (const auto& c : faina::parseCertificateChain(s)) (void)faina::certificateMatchesHost(c, "printer.home.arpa");
  return 0;
}
