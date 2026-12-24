// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/script_runner.hpp"

#include <chrono>
#include <thread>

namespace faina::app {

namespace {
std::uint64_t nowMs() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
}  // namespace

const char* usbStateId(UsbState s) {
  switch (s) {
    case UsbState::Closed: return "closed";
    case UsbState::Waiting: return "waiting";
    case UsbState::Ready: return "ready";
    case UsbState::Suspended: return "suspended";
    case UsbState::Busy: return "busy";
    case UsbState::Unsupported: return "unsupported";
    case UsbState::Error: return "error";
  }
  return "closed";
}

ScriptRunner::ScriptRunner(KeyboardDevice& device) : dev_(device), gate_(device) {
  worker_.start([this] { loop(); }, 128 * 1024);
}

ScriptRunner::~ScriptRunner() {
  {
    std::lock_guard<std::mutex> l(mu_);
    quit_ = true;
  }
  worker_.join();
}

void ScriptRunner::connect() {
  std::lock_guard<std::mutex> l(mu_);
  wantOpen_ = true;
}

void ScriptRunner::disconnect() {
  std::lock_guard<std::mutex> l(mu_);
  wantOpen_ = false;
  if (player_ && !player_->ended()) cmd_ = Cmd::Stop;
}

script::RunPermit ScriptRunner::confirm(const script::RunSummary& summary) {
  std::lock_guard<std::mutex> l(mu_);
  return gate_.confirm(summary);
}

bool ScriptRunner::start(const script::Program& program, script::RunPermit permit, const script::RunSummary& summary) {
  std::lock_guard<std::mutex> l(mu_);
  if (!isOpen_ || snap_.usb.state != UsbState::Ready || (player_ && !player_->ended()) || startPending_) return false;
  if (summary.durationMs != program.durationMs || summary.layout != program.layout) return false;
  if (!gate_.open(std::move(permit), summary)) return false;
  program_ = std::make_unique<script::Program>(program);
  player_ = std::make_unique<script::Player>(*program_, gate_);
  startPending_ = true;
  cmd_ = Cmd::None;
  snap_.running = true;
  return true;
}

void ScriptRunner::pause() {
  std::lock_guard<std::mutex> l(mu_);
  if (player_ && !player_->ended()) cmd_ = Cmd::Pause;
}

void ScriptRunner::resume() {
  std::lock_guard<std::mutex> l(mu_);
  if (player_ && !player_->ended()) cmd_ = Cmd::Resume;
}

void ScriptRunner::stop() {
  std::lock_guard<std::mutex> l(mu_);
  if (player_ && !player_->ended()) cmd_ = Cmd::Stop;
}

ScriptRunner::Snapshot ScriptRunner::snapshot() const {
  std::lock_guard<std::mutex> l(mu_);
  return snap_;
}

void ScriptRunner::loop() {
  // Device calls happen only on this thread; the lock is held for one short step at a
  // time (a USB report waits at most a few hundred milliseconds for the host).
  while (true) {
    {
      std::lock_guard<std::mutex> l(mu_);
      if (quit_) {
        if (player_ && !player_->ended()) player_->stop(script::StopReason::Exit);
        gate_.finish();
        if (isOpen_) dev_.close();
        isOpen_ = false;
        return;
      }
      if (wantOpen_ && !isOpen_) {
        snap_.usb = dev_.open();
        isOpen_ = snap_.usb.state != UsbState::Unsupported && snap_.usb.state != UsbState::Busy &&
                  snap_.usb.state != UsbState::Error;
        if (!isOpen_) wantOpen_ = false;
      } else if (!wantOpen_ && isOpen_ && !(player_ && !player_->ended())) {
        gate_.finish();
        dev_.close();
        isOpen_ = false;
        snap_.usb = {UsbState::Closed, "", "", -1};
      }
      if (isOpen_) {
        dev_.service();
        snap_.usb = dev_.status();
      }
      if (player_) {
        std::uint64_t t = nowMs();
        if (startPending_) {
          player_->start(t);
          startPending_ = false;
        }
        switch (cmd_) {
          case Cmd::Stop: player_->stop(script::StopReason::User); break;
          case Cmd::Pause: player_->pause(); break;
          case Cmd::Resume: player_->resume(t); break;
          case Cmd::None: break;
        }
        cmd_ = Cmd::None;
        player_->tick(t);
        if (player_->ended() && gate_.isOpen()) gate_.finish();
        snap_.player = player_->state();
        snap_.reason = player_->reason();
        snap_.position = player_->position();
        snap_.size = player_->size();
        snap_.line = player_->line();
        snap_.elapsedMs = player_->elapsedMs();
        snap_.keyDown = player_->keyDown();
        snap_.running = !player_->ended();
      }
      snap_.connectRequested = wantOpen_;
      snap_.refused = gate_.refused();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

}  // namespace faina::app
