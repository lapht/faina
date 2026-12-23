// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/job.hpp"

namespace faina::app {

Job::~Job() {
  cancel_->cancel();
  worker_.join();
}

bool Job::start(Fn fn) {
  if (running_.load()) return false;
  worker_.join();
  cancel_ = std::make_unique<CancelToken>();
  setProgress(0, 0);
  running_ = true;
  bool ok = worker_.start([this, fn] {
    fn(*this);
    ++generation_;
    running_ = false;
  });
  if (!ok) running_ = false;
  return ok;
}

void Job::setProgress(std::size_t done, std::size_t total) {
  std::lock_guard<std::mutex> lock(mu_);
  done_ = done;
  total_ = total;
}

std::pair<std::size_t, std::size_t> Job::progress() const {
  std::lock_guard<std::mutex> lock(mu_);
  return {done_, total_};
}

void Job::wait() { worker_.join(); }

}  // namespace faina::app
