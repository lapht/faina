// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Concurrent TCP exchanges on non-blocking sockets driven by poll().
// One thread, a bounded number of sockets in flight, a pause between new
// connections. Works with libnx's default of 3 BSD sessions because no call
// blocks inside the BSD service.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "faina/ipv4.hpp"
#include "faina/platform.hpp"

namespace faina {

struct TcpTask {
  Ipv4 address;
  std::uint16_t port = 0;
  std::string payload;           // sent right after the connection is established
  std::size_t maxRead = 0;       // 0: close as soon as connected
  int connectTimeoutMs = 1000;
  int readTimeoutMs = 1500;      // total time after connect for sending + reading
  // Optional: return true once enough data has arrived.
  std::function<bool(const std::string&)> complete;
};

enum class TcpState {
  Open,         // connection established
  Refused,      // RST: port closed, but the host answered
  Timeout,      // no answer (filtered or host down)
  Unreachable,  // host/network unreachable
  Error,        // local error
  Cancelled,
};
const char* tcpStateId(TcpState s);

struct TcpOutcome {
  TcpState state = TcpState::Error;
  int sysError = 0;
  std::string data;          // raw bytes received (untrusted)
  bool peerClosed = false;
  bool truncated = false;    // stopped at maxRead
  std::uint32_t connectMs = 0;
};

struct EngineOptions {
  int maxInFlight = 8;        // sockets open at the same time
  int startIntervalMs = 10;   // pause between starting two connections
};

std::vector<TcpOutcome> runTcpTasks(Platform& platform, const std::vector<TcpTask>& tasks,
                                    const EngineOptions& options, const CancelToken* cancel = nullptr,
                                    const ProgressFn& progress = {}, const char* phase = "phase.tcp");

}  // namespace faina
