// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/engine.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

#include "sock.hpp"

namespace faina {

const char* tcpStateId(TcpState s) {
  switch (s) {
    case TcpState::Open: return "open";
    case TcpState::Refused: return "closed";
    case TcpState::Timeout: return "filtered";
    case TcpState::Unreachable: return "unreachable";
    case TcpState::Error: return "error";
    case TcpState::Cancelled: return "cancelled";
  }
  return "error";
}

namespace {

using detail::Fd;

enum class Phase { Connecting, Sending, Reading };

struct Active {
  std::size_t index = 0;
  Fd fd;
  Phase phase = Phase::Connecting;
  std::uint64_t started = 0;
  std::uint64_t deadline = 0;
  std::size_t sent = 0;
};

TcpState classifyConnectError(int e) {
  switch (e) {
    case ECONNREFUSED: return TcpState::Refused;
    case EHOSTUNREACH:
    case ENETUNREACH:
#ifdef EHOSTDOWN
    case EHOSTDOWN:
#endif
      return TcpState::Unreachable;
    case ETIMEDOUT: return TcpState::Timeout;
    default: return TcpState::Error;
  }
}

constexpr int kPollSliceMs = 50;  // upper bound so cancellation is noticed quickly
constexpr std::size_t kRecvChunk = 4096;

}  // namespace

std::vector<TcpOutcome> runTcpTasks(Platform& platform, const std::vector<TcpTask>& tasks,
                                    const EngineOptions& options, const CancelToken* cancel,
                                    const ProgressFn& progress, const char* phase) {
  std::vector<TcpOutcome> out(tasks.size());
  std::vector<Active> active;
  const std::size_t maxInFlight = static_cast<std::size_t>(std::clamp(options.maxInFlight, 1, 256));
  const std::uint64_t interval = static_cast<std::uint64_t>(std::max(0, options.startIntervalMs));
  std::size_t next = 0, done = 0;
  std::uint64_t nextStart = platform.monotonicMs();

  auto finish = [&](std::size_t activeIdx, TcpState st, int err) {
    Active& a = active[activeIdx];
    out[a.index].state = st;
    out[a.index].sysError = err;
    active.erase(active.begin() + static_cast<std::ptrdiff_t>(activeIdx));
    ++done;
    if (progress) progress(phase, done, tasks.size());
  };

  auto connected = [&](Active& a, std::uint64_t now) {
    const TcpTask& t = tasks[a.index];
    out[a.index].connectMs = static_cast<std::uint32_t>(now - a.started);
    a.deadline = now + static_cast<std::uint64_t>(std::max(0, t.readTimeoutMs));
    a.phase = !t.payload.empty() ? Phase::Sending : Phase::Reading;
  };

  if (progress) progress(phase, 0, tasks.size());

  while (done < tasks.size()) {
    std::uint64_t now = platform.monotonicMs();
    if (isCancelled(cancel)) {
      for (auto& a : active) out[a.index].state = TcpState::Cancelled;
      for (std::size_t i = next; i < tasks.size(); ++i) out[i].state = TcpState::Cancelled;
      active.clear();
      break;
    }

    // Start new connections, respecting the in-flight limit and the pace.
    while (next < tasks.size() && active.size() < maxInFlight && now >= nextStart) {
      const TcpTask& t = tasks[next];
      Active a;
      a.index = next++;
      a.started = now;
      a.deadline = now + static_cast<std::uint64_t>(std::max(1, t.connectTimeoutMs));
      nextStart = now + interval;
      a.fd = Fd(::socket(AF_INET, SOCK_STREAM, 0));
      if (!a.fd.valid() || !detail::setNonBlocking(a.fd.get())) {
        out[a.index].state = TcpState::Error;
        out[a.index].sysError = errno;
        ++done;
        if (progress) progress(phase, done, tasks.size());
        continue;
      }
      detail::noSigPipe(a.fd.get());
      sockaddr_in sa = detail::toSockaddr(t.address, t.port);
      int rc = ::connect(a.fd.get(), reinterpret_cast<const sockaddr*>(&sa), sizeof sa);
      if (rc == 0) {
        active.push_back(std::move(a));
        connected(active.back(), now);
        if (t.payload.empty() && t.maxRead == 0) finish(active.size() - 1, TcpState::Open, 0);
        continue;
      }
      int e = errno;
      if (!detail::wouldBlock(e)) {
        out[a.index].state = classifyConnectError(e);
        out[a.index].sysError = e;
        ++done;
        if (progress) progress(phase, done, tasks.size());
        continue;
      }
      active.push_back(std::move(a));
    }

    if (active.empty()) {
      if (next >= tasks.size()) break;
      // Waiting for the pacing interval only.
      std::uint64_t wait = nextStart > now ? nextStart - now : 0;
      std::this_thread::sleep_for(std::chrono::milliseconds(std::min<std::uint64_t>(wait, kPollSliceMs)));
      continue;
    }

    std::vector<pollfd> pfds(active.size());
    std::uint64_t soonest = now + kPollSliceMs;
    for (std::size_t i = 0; i < active.size(); ++i) {
      pfds[i].fd = active[i].fd.get();
      pfds[i].events = active[i].phase == Phase::Reading ? POLLIN : POLLOUT;
      pfds[i].revents = 0;
      soonest = std::min(soonest, active[i].deadline);
    }
    if (next < tasks.size() && active.size() < maxInFlight) soonest = std::min(soonest, nextStart);
    int timeout = soonest > now ? static_cast<int>(soonest - now) : 0;
    int n = ::poll(pfds.data(), static_cast<nfds_t>(pfds.size()), timeout);
    if (n < 0 && errno != EINTR) {
      int e = errno;
      while (!active.empty()) finish(active.size() - 1, TcpState::Error, e);
      continue;
    }
    now = platform.monotonicMs();

    // Walk backwards so finish() can erase safely; pfds stays index-aligned.
    for (std::size_t ri = active.size(); ri-- > 0;) {
      Active& a = active[ri];
      const TcpTask& t = tasks[a.index];
      TcpOutcome& o = out[a.index];
      short re = pfds[ri].revents;

      if (a.phase == Phase::Connecting) {
        if (re != 0) {
          int soerr = 0;
          socklen_t len = sizeof soerr;
          if (::getsockopt(a.fd.get(), SOL_SOCKET, SO_ERROR, &soerr, &len) != 0) soerr = errno;
          if (soerr != 0) {
            finish(ri, classifyConnectError(soerr), soerr);
            continue;
          }
          connected(a, now);
          if (t.payload.empty() && t.maxRead == 0) {
            finish(ri, TcpState::Open, 0);
            continue;
          }
          continue;  // next poll round handles send/recv
        }
        if (now >= a.deadline) finish(ri, TcpState::Timeout, ETIMEDOUT);
        continue;
      }

      if (a.phase == Phase::Sending && (re & (POLLOUT | POLLERR | POLLHUP))) {
        ssize_t s = ::send(a.fd.get(), t.payload.data() + a.sent, t.payload.size() - a.sent, detail::sendFlags());
        if (s > 0) {
          a.sent += static_cast<std::size_t>(s);
          if (a.sent >= t.payload.size()) {
            if (t.maxRead == 0) {
              finish(ri, TcpState::Open, 0);
              continue;
            }
            a.phase = Phase::Reading;
          }
        } else if (s < 0 && !detail::wouldBlock(errno)) {
          o.peerClosed = true;
          finish(ri, TcpState::Open, errno);
          continue;
        }
      } else if (a.phase == Phase::Reading && (re & (POLLIN | POLLERR | POLLHUP))) {
        char buf[kRecvChunk];
        std::size_t room = t.maxRead > o.data.size() ? t.maxRead - o.data.size() : 0;
        ssize_t r = ::recv(a.fd.get(), buf, std::min(room, sizeof buf), 0);
        if (r > 0) {
          o.data.append(buf, static_cast<std::size_t>(r));
          if (o.data.size() >= t.maxRead) {
            o.truncated = true;
            finish(ri, TcpState::Open, 0);
            continue;
          }
          if (t.complete && t.complete(o.data)) {
            finish(ri, TcpState::Open, 0);
            continue;
          }
        } else if (r == 0) {
          o.peerClosed = true;
          finish(ri, TcpState::Open, 0);
          continue;
        } else if (!detail::wouldBlock(errno)) {
          o.peerClosed = true;  // e.g. ECONNRESET after a banner
          finish(ri, TcpState::Open, errno);
          continue;
        }
      }
      if (now >= a.deadline) finish(ri, TcpState::Open, 0);  // connected; read window over
    }
  }
  return out;
}

}  // namespace faina
