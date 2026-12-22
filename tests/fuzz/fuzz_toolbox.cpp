// SPDX-License-Identifier: GPL-3.0-or-later
#include <string>

#include "faina/ipv4.hpp"
#include "faina/scan.hpp"
#include "faina/toolbox.hpp"

extern "C" int LLVMFuzzerTestOneInput(const unsigned char* data, size_t size) {
  std::string s(reinterpret_cast<const char*>(data), size);
  namespace tb = faina::toolbox;
  if (auto d = tb::base64Decode(s)) {
    // Round trip must hold for whatever decoded.
    if (*tb::base64Decode(tb::base64Encode(*d)) != *d) __builtin_trap();
  }
  (void)tb::hexDecode(s);
  (void)tb::urlDecode(s);
  (void)tb::decodeJwt(s);
  (void)faina::subnetInfo(s);
  (void)faina::Cidr::parse(s);
  (void)faina::parsePortList(s, 4096);
  return 0;
}
