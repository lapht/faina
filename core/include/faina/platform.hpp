// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The small surface where PC and Switch differ. Everything else in the core
// uses plain BSD sockets (socket/connect/poll/fcntl(F_SETFL, O_NONBLOCK)),
// which libnx provides on top of bsd:u.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "faina/ipv4.hpp"

namespace faina {

struct NetInterface {
  std::string name;  // "eth0", "wlan" (may be empty)
  Ipv4 address;
  Ipv4 netmask;
};

enum class IcmpMode {
  Unavailable,
  Datagram,  // unprivileged ICMP datagram socket (Linux, macOS): kernel may rewrite the echo id
  Raw,       // raw ICMP socket; replies may include the IPv4 header (Switch bsd:u, root on Linux)
};

struct IcmpSocket {
  int fd = -1;
  IcmpMode mode = IcmpMode::Unavailable;
  int error = 0;  // errno when unavailable
};

class Platform {
 public:
  virtual ~Platform() = default;
  virtual const char* name() const = 0;
  // Opens a non-blocking ICMP echo socket, or returns mode Unavailable.
  virtual IcmpSocket openIcmpSocket() = 0;
  // Active IPv4 interfaces, loopback excluded.
  virtual std::vector<NetInterface> interfaces() = 0;
  // Wall clock (seconds since the Unix epoch). May be wrong on a console.
  virtual std::int64_t wallClockUnix() = 0;
  // Monotonic milliseconds, for timeouts.
  virtual std::uint64_t monotonicMs() = 0;
  // Cryptographically secure random bytes.
  virtual bool randomBytes(std::uint8_t* out, std::size_t len) = 0;
};

#if defined(FAINA_HAVE_POSIX_PLATFORM)
// Linux and macOS implementation.
Platform& posixPlatform();
#endif

// Cooperative cancellation: long operations poll this between steps.
class CancelToken {
 public:
  void cancel() { flag_.store(true); }
  bool cancelled() const { return flag_.load(); }

 private:
  std::atomic<bool> flag_{false};
};

inline bool isCancelled(const CancelToken* t) { return t != nullptr && t->cancelled(); }

// Progress: done/total units of the current phase. Phase is an identifier, e.g. "phase.portscan".
using ProgressFn = std::function<void(const char* phase, std::size_t done, std::size_t total)>;

}  // namespace faina
