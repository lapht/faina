// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/thread.hpp"

#include <pthread.h>

namespace faina::app {

struct Worker::Impl {
  pthread_t thread{};
  std::function<void()> fn;
  static void* run(void* self) {
    static_cast<Impl*>(self)->fn();
    return nullptr;
  }
};

Worker::Worker() = default;
Worker::~Worker() { join(); }

bool Worker::start(std::function<void()> fn, std::size_t stackBytes) {
  if (impl_) return false;
  auto impl = std::make_unique<Impl>();
  impl->fn = std::move(fn);
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, stackBytes);
  int rc = pthread_create(&impl->thread, &attr, &Impl::run, impl.get());
  pthread_attr_destroy(&attr);
  if (rc != 0) return false;
  impl_ = std::move(impl);
  return true;
}

void Worker::join() {
  if (!impl_) return;
  pthread_join(impl_->thread, nullptr);
  impl_.reset();
}

bool Worker::joinable() const { return impl_ != nullptr; }

}  // namespace faina::app
