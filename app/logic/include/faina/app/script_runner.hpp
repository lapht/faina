// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Plays a confirmed script on a real keyboard output (#20) from its own thread, so the
// UI never waits for USB and the device is serviced every millisecond (enumeration and
// control requests need it). The device is behind KeyboardDevice: the Switch USB
// keyboard (app/source/usb_keyboard_switch.cpp), "not available" on PC, fakes in tests.
// Everything that ends a run (stop, error, cable, exit) goes through Player::stop or
// its failure path: the last report releases every key.

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include "faina/app/thread.hpp"
#include "faina/message.hpp"
#include "faina/script_engine.hpp"

namespace faina::app {

enum class UsbState {
  Closed,       // not opened (the user did not ask to connect)
  Waiting,      // opened, no computer has configured the keyboard yet (cable?)
  Ready,        // a computer uses the keyboard
  Suspended,    // the computer suspended USB (sleeping)
  Busy,         // usb:ds is held by another program
  Unsupported,  // not on this platform or launch mode
  Error,        // a USB error; see code
};
const char* usbStateId(UsbState s);  // "closed", "waiting", ...

struct UsbStatus {
  UsbState state = UsbState::Closed;
  std::string code;         // system result code, e.g. "2140-0005"
  std::string detail;       // studio.usb.detail.<id>, may be empty
  long enumerationMs = -1;  // time from open to Ready, -1 until then
};

class KeyboardDevice : public script::KeyboardOutput {
 public:
  // Opens the USB service and registers the keyboard. Called on the runner thread.
  virtual UsbStatus open() = 0;
  // Releases every key if possible, then closes the service (the host sees it unplug).
  virtual void close() = 0;
  virtual void service() = 0;
  virtual UsbStatus status() const = 0;
};

// A device that is never available (PC, or a launch mode without USB).
class UnavailableDevice : public KeyboardDevice {
 public:
  explicit UnavailableDevice(std::string detail) : detail_(std::move(detail)) {}
  UsbStatus open() override { return status(); }
  void close() override {}
  void service() override {}
  UsbStatus status() const override { return {UsbState::Unsupported, "", detail_, -1}; }
  bool send(const script::Report&) override { return false; }
  bool connected() const override { return false; }

 private:
  std::string detail_;
};

// What the runner thread checks by itself while a run goes on, so a run stops even if
// the UI thread does not get to it (decision 0030, as the USB spike did). Empty
// functions: always in focus, steady_clock and time().
struct RunnerGuard {
  std::function<bool()> inFocus;            // false: HOME or a system screen
  std::function<std::uint64_t()> monoMs;    // monotonic clock
  std::function<std::int64_t()> wallUnix;   // wall clock, seconds
  // A run stops as Sleep when the wall clock moved this much further than the
  // monotonic one, or the monotonic one moved this much between two looks (one look
  // per millisecond; a USB report waits a few hundred milliseconds at most).
  std::int64_t sleepJumpMs = 3000, sleepGapMs = 3000;
};

class ScriptRunner {
 public:
  explicit ScriptRunner(KeyboardDevice& device, RunnerGuard guard = {});
  ~ScriptRunner();  // stops a run, closes the device, joins the thread
  ScriptRunner(const ScriptRunner&) = delete;
  ScriptRunner& operator=(const ScriptRunner&) = delete;

  // Opens the device when the user asks to connect; never on its own.
  void connect();
  void disconnect();
  // The confirmation screen calls this when the user accepts (#23).
  script::RunPermit confirm(const script::RunSummary& summary);
  // Starts a run of exactly the confirmed script. False (nothing sent) if the keyboard
  // is not ready, a run is going on, or the permit is not for this summary.
  bool start(const script::Program& program, script::RunPermit permit, const script::RunSummary& summary);
  void pause();
  void resume();
  void stop(script::StopReason reason = script::StopReason::User);

  struct Snapshot {
    UsbStatus usb;
    bool connectRequested = false;
    bool running = false;  // a run exists and has not ended
    script::PlayerState player = script::PlayerState::Ready;
    script::StopReason reason = script::StopReason::None;
    std::size_t position = 0, size = 0;
    int line = 0;
    std::uint64_t elapsedMs = 0;
    bool keyDown = false;
    std::size_t refused = 0;  // reports the gate refused (should stay 0)
  };
  Snapshot snapshot() const;

 private:
  void loop();
  enum class Cmd { None, Pause, Resume, Stop };
  KeyboardDevice& dev_;
  RunnerGuard guard_;
  script::StopReason stopReason_ = script::StopReason::User;
  script::RunGate gate_;
  mutable std::mutex mu_;
  bool quit_ = false, wantOpen_ = false, isOpen_ = false;
  Cmd cmd_ = Cmd::None;
  std::unique_ptr<script::Program> program_;
  std::unique_ptr<script::Player> player_;
  bool startPending_ = false;
  Snapshot snap_;
  Worker worker_;
};

}  // namespace faina::app
