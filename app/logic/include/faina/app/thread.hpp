// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Worker threads with an explicit stack size: the TLS handshake (mbedTLS) needs more
// stack than some platform defaults give a new thread.

#include <cstddef>
#include <functional>
#include <memory>

namespace faina::app {

class Worker {
 public:
  Worker();
  ~Worker();  // joins
  Worker(const Worker&) = delete;
  Worker& operator=(const Worker&) = delete;

  // Starts `fn` on a new thread. False if a thread is already running or creation failed.
  bool start(std::function<void()> fn, std::size_t stackBytes = 512 * 1024);
  void join();
  bool joinable() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace faina::app
