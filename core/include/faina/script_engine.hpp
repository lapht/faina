// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// USB Script Studio engine (#19): turns parsed events and a layout into boot keyboard
// reports (USB HID 1.11, appendix B: modifiers, reserved byte, six usages) and plays
// them through an interchangeable output. The simulator is always available; the USB
// output (#20) sits behind the same interface and only accepts a run that the user
// confirmed (RunGate, #23). Stop, errors, disconnection and exit all end the same way:
// an all-zero report that releases every key.

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "faina/keyboard_layout.hpp"
#include "faina/message.hpp"
#include "faina/script.hpp"

namespace faina::script {

using Report = std::array<std::uint8_t, 8>;
constexpr Report kReleaseAll{};

struct Step {
  enum class Kind { Press, Release, Wait };
  Kind kind = Kind::Wait;
  Report report{};     // Press and Release (all zero for a release)
  unsigned afterMs = 0;  // pause after this step
  int line = 0;          // source line
  std::string label;     // what it is: "a", "Ctrl+S", "Shift+Digit1", "1000 ms"
};

struct Program {
  std::vector<Step> steps;
  std::vector<Diagnostic> diagnostics;  // characters missing from the layout, with line and column
  std::uint64_t durationMs = 0;
  std::string layout;                   // layout id
  bool ok() const { return diagnostics.empty(); }
};

// Errors (script.diag.missing_char, line and column) for every character the layout
// cannot type; the program is empty unless every character can be typed.
Program compile(const Script& script, const Layout& layout);

// Where reports go. Implementations: SimulatorOutput (here), the Switch USB keyboard
// (app/source, #20), test fakes.
class KeyboardOutput {
 public:
  virtual ~KeyboardOutput() = default;
  // Delivers one report; false on any failure (the player then stops the run).
  virtual bool send(const Report& r) = 0;
  // False when the host is gone (cable, reset): the player stops the run.
  virtual bool connected() const = 0;
};

// What a host with the given layout would receive: the typed text and the
// combinations, in order. Records every report too.
class SimulatorOutput : public KeyboardOutput {
 public:
  explicit SimulatorOutput(const Layout& layout) : layout_(layout) {}
  bool send(const Report& r) override;
  bool connected() const override { return true; }
  const std::vector<Report>& reports() const { return reports_; }
  // Text typed so far; combinations appear as "[Ctrl+S]", Enter as a new line.
  const std::string& received() const { return received_; }
  bool keysDown() const { return reports_.empty() ? false : reports_.back() != kReleaseAll; }

 private:
  const Layout& layout_;
  std::vector<Report> reports_;
  std::string received_;
  std::vector<Stroke> pending_;  // first strokes of a dead-key sequence
  Report down_{};
};

enum class PlayerState { Ready, Running, Paused, Finished, Stopped, Failed };
// FocusLost: HOME or a system screen took the focus; Sleep: the console slept (both
// found by the app's runner thread, #20, decision 0030).
enum class StopReason { None, User, OutputError, Disconnected, Exit, NotAllowed, FocusLost, Sleep };
const char* stopReasonId(StopReason r);  // "user", "output_error", ...

// Plays a program step by step against a clock in milliseconds supplied by the caller
// (no threads, no sleeping: the UI loop or a test drives it with tick()).
class Player {
 public:
  Player(const Program& program, KeyboardOutput& out);
  void start(std::uint64_t nowMs);
  void tick(std::uint64_t nowMs);
  // Pause releases every key first, so nothing is held while paused.
  void pause();
  void resume(std::uint64_t nowMs);
  // While paused: one step (a press with its release, or a wait), then paused again.
  void step(std::uint64_t nowMs);
  // Any state: sends the all-zero report (once more, even if nothing is down) and ends.
  void stop(StopReason reason = StopReason::User);

  PlayerState state() const { return state_; }
  StopReason reason() const { return reason_; }
  std::size_t position() const { return pos_; }  // steps done
  std::size_t size() const { return program_.steps.size(); }
  int line() const;                              // line of the next step (or the last)
  std::uint64_t elapsedMs() const { return elapsed_; }
  bool keyDown() const { return keyDown_; }
  // The last report given to the output released every key (true before any report).
  bool lastReportReleasedAll() const { return lastReleased_; }
  bool ended() const {
    return state_ == PlayerState::Finished || state_ == PlayerState::Stopped || state_ == PlayerState::Failed;
  }

 private:
  bool deliver(const Report& r);
  void fail(StopReason reason);
  bool runOne(std::uint64_t nowMs);

  const Program& program_;
  KeyboardOutput& out_;
  PlayerState state_ = PlayerState::Ready;
  StopReason reason_ = StopReason::None;
  std::size_t pos_ = 0;
  std::uint64_t nextAt_ = 0, elapsed_ = 0, startedAt_ = 0;
  bool keyDown_ = false, lastReleased_ = true;
};

// A summary the user confirms before a run on a real keyboard output (#23).
struct RunSummary {
  std::string scriptId;  // file name or built-in id
  std::uint64_t scriptHash = 0;
  std::size_t lines = 0;
  std::uint64_t durationMs = 0;
  std::string layout;
  bool builtIn = false;
};
std::uint64_t hashScript(std::string_view source);  // FNV-1a 64

// One confirmation allows exactly one run of exactly that summary. It can only be made
// by RunGate::confirm(), which the interface calls when the user accepts the
// confirmation screen; it is consumed by the run.
class RunPermit {
 public:
  RunPermit(RunPermit&&) noexcept = default;
  RunPermit& operator=(RunPermit&&) noexcept = default;
  RunPermit(const RunPermit&) = delete;
  RunPermit& operator=(const RunPermit&) = delete;
  const RunSummary& summary() const { return summary_; }

 private:
  friend class RunGate;
  RunPermit(RunSummary s, std::uint64_t serial) : summary_(std::move(s)), serial_(serial) {}
  RunSummary summary_;
  std::uint64_t serial_ = 0;
};

// Wraps a real output (USB). Every report is refused unless a run was opened with a
// permit whose summary matches; the run ends with finish(), and the next run needs a
// new permit. Nothing reaches the inner output otherwise, except the all-zero release.
class RunGate : public KeyboardOutput {
 public:
  explicit RunGate(KeyboardOutput& inner) : inner_(inner) {}
  RunPermit confirm(const RunSummary& s);
  // Opens a run; false if the permit is for another script or was already used.
  bool open(RunPermit permit, const RunSummary& now);
  void finish();
  bool isOpen() const { return open_; }
  bool send(const Report& r) override;
  bool connected() const override { return inner_.connected(); }
  std::size_t refused() const { return refused_; }

 private:
  KeyboardOutput& inner_;
  std::uint64_t nextSerial_ = 1, openSerial_ = 0;
  std::vector<std::uint64_t> used_;
  bool open_ = false;
  std::size_t refused_ = 0;
};

// A human-readable form of a report for previews: "Shift+KeyA", "release".
std::string describeReport(const Report& r);

}  // namespace faina::script
