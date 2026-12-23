// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A network task of one of the 0.2 tools (trust ledger, UPnP, privacy, DNS, guest
// test) on a worker thread. The UI keeps the Job in the app context, not in a screen,
// so leaving the screen never waits for the network; it polls running()/progress()
// and reads the result from state shared with the task. cancel() asks the task to
// stop at its next check; the destructor cancels and joins (app exit).

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <utility>

#include "faina/app/thread.hpp"
#include "faina/platform.hpp"

namespace faina::app {

class Job {
 public:
  using Fn = std::function<void(Job& job)>;
  Job() = default;
  ~Job();
  Job(const Job&) = delete;
  Job& operator=(const Job&) = delete;

  // False when a task is still running.
  bool start(Fn fn);
  void cancel() { cancel_->cancel(); }
  bool running() const { return running_.load(); }
  const CancelToken& token() const { return *cancel_; }
  bool cancelled() const { return cancel_->cancelled(); }

  void setProgress(std::size_t done, std::size_t total);
  std::pair<std::size_t, std::size_t> progress() const;
  // Increments each time a task finishes, so a screen can tell a new result.
  unsigned generation() const { return generation_.load(); }
  void wait();  // tests

 private:
  Worker worker_;
  std::unique_ptr<CancelToken> cancel_ = std::make_unique<CancelToken>();
  std::atomic<bool> running_{false};
  std::atomic<unsigned> generation_{0};
  mutable std::mutex mu_;
  std::size_t done_ = 0, total_ = 0;
};

}  // namespace faina::app
