// SPDX-License-Identifier: GPL-3.0-or-later
// Switch implementation of faina::Platform on top of libnx.
// Builds for Switch; not tested on a console yet (CONTRIBUTING.md, "Current state").
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <switch.h>
#include <unistd.h>

#include <cerrno>
#include <ctime>

#include "platform_switch.hpp"

namespace faina {

const char* SwitchPlatform::name() const { return "switch"; }

IcmpSocket SwitchPlatform::openIcmpSocket() {
  IcmpSocket s;
  // bsd:u allows SOCK_RAW only for (AF_INET, SOCK_RAW, IPPROTO_ICMP), i.e. IPv4 ping.
  int fd = ::socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
  if (fd < 0) {
    s.error = errno;
    return s;
  }
  if (::fcntl(fd, F_SETFL, O_NONBLOCK) != 0) {
    s.error = errno;
    ::close(fd);
    return s;
  }
  s.fd = fd;
  s.mode = IcmpMode::Raw;
  return s;
}

std::vector<NetInterface> SwitchPlatform::interfaces() {
  std::vector<NetInterface> out;
  if (R_FAILED(nifmInitialize(NifmServiceType_User))) return out;
  u32 addr = 0, mask = 0, gw = 0, dns1 = 0, dns2 = 0;
  if (R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&addr, &mask, &gw, &dns1, &dns2)) && addr != 0) {
    NetInterface ni;
    ni.name = "nifm";
    // nifm returns addresses as in_addr.s_addr (network byte order).
    ni.address = Ipv4{ntohl(addr)};
    ni.netmask = Ipv4{ntohl(mask)};
    out.push_back(ni);
  }
  nifmExit();
  return out;
}

std::int64_t SwitchPlatform::wallClockUnix() { return static_cast<std::int64_t>(std::time(nullptr)); }

std::uint64_t SwitchPlatform::monotonicMs() { return armTicksToNs(armGetSystemTick()) / 1000000ULL; }

bool SwitchPlatform::randomBytes(std::uint8_t* out, std::size_t len) {
  randomGet(out, len);
  return true;
}

}  // namespace faina
