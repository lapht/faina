// SPDX-License-Identifier: GPL-3.0-or-later
// Linux and macOS platform. Not compiled for Switch (see app/source/platform_switch.cpp).
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/types.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "faina/platform.hpp"
#include "sock.hpp"

#if defined(__linux__)
#include <sys/random.h>
#endif

namespace faina {

namespace {

class PosixPlatform final : public Platform {
 public:
  const char* name() const override {
#if defined(__APPLE__)
    return "macos";
#else
    return "linux";
#endif
  }

  IcmpSocket openIcmpSocket() override {
    IcmpSocket s;
    // Unprivileged "ping sockets": Linux (net.ipv4.ping_group_range) and macOS.
    int fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_ICMP);
    if (fd >= 0) {
      s.mode = IcmpMode::Datagram;
    } else {
      s.error = errno;
      fd = ::socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);  // root / CAP_NET_RAW
      if (fd < 0) return s;
      s.mode = IcmpMode::Raw;
    }
    if (!detail::setNonBlocking(fd)) {
      s.error = errno;
      ::close(fd);
      s.mode = IcmpMode::Unavailable;
      return s;
    }
    s.fd = fd;
    s.error = 0;
    return s;
  }

  std::vector<NetInterface> interfaces() override {
    std::vector<NetInterface> out;
    ifaddrs* list = nullptr;
    if (::getifaddrs(&list) != 0) return out;
    for (ifaddrs* it = list; it != nullptr; it = it->ifa_next) {
      if (it->ifa_addr == nullptr || it->ifa_netmask == nullptr) continue;
      if (it->ifa_addr->sa_family != AF_INET) continue;
      if ((it->ifa_flags & IFF_UP) == 0 || (it->ifa_flags & IFF_LOOPBACK) != 0) continue;
      NetInterface ni;
      ni.name = it->ifa_name ? it->ifa_name : "";
      ni.address = detail::fromSockaddr(*reinterpret_cast<const sockaddr_in*>(it->ifa_addr));
      ni.netmask = detail::fromSockaddr(*reinterpret_cast<const sockaddr_in*>(it->ifa_netmask));
      out.push_back(ni);
    }
    ::freeifaddrs(list);
    return out;
  }

  std::int64_t wallClockUnix() override { return static_cast<std::int64_t>(std::time(nullptr)); }

  std::uint64_t monotonicMs() override {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
  }

  bool randomBytes(std::uint8_t* out, std::size_t len) override {
#if defined(__APPLE__)
    arc4random_buf(out, len);
    return true;
#elif defined(__linux__)
    std::size_t got = 0;
    while (got < len) {
      ssize_t r = ::getrandom(out + got, len - got, 0);
      if (r < 0) {
        if (errno == EINTR) continue;
        return false;
      }
      got += static_cast<std::size_t>(r);
    }
    return true;
#else
    FILE* f = std::fopen("/dev/urandom", "rb");
    if (!f) return false;
    bool ok = std::fread(out, 1, len, f) == len;
    std::fclose(f);
    return ok;
#endif
  }
};

}  // namespace

Platform& posixPlatform() {
  static PosixPlatform p;
  return p;
}

}  // namespace faina
