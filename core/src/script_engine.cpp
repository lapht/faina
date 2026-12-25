// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/script_engine.hpp"

#include <algorithm>

namespace faina::script {

namespace {

Report pressReport(std::uint8_t mods, const std::vector<std::uint8_t>& usages) {
  Report r{};
  r[0] = mods;
  for (std::size_t i = 0; i < usages.size() && i < 6; ++i) r[2 + i] = usages[i];
  return r;
}

std::string modNames(std::uint8_t m) {
  std::string out;
  if (m & (kCtrl | kRightCtrl)) out += "Ctrl+";
  if (m & (kShift | kRightShift)) out += "Shift+";
  if (m & kAlt) out += "Alt+";
  if (m & kAltGr) out += "AltGr+";
  if (m & (kGui | kRightGui)) out += "GUI+";
  return out;
}

std::string usageName(std::uint8_t u) {
  std::string n = namedKeyName(u);
  if (!n.empty()) return n;
  n = usageKeyCode(u);
  if (n.size() == 4 && n.compare(0, 3, "Key") == 0) return n.substr(3);    // KeyS -> S
  if (n.size() == 6 && n.compare(0, 5, "Digit") == 0) return n.substr(5);  // Digit1 -> 1
  if (!n.empty()) return n;
  char b[8];
  std::snprintf(b, sizeof(b), "0x%02X", u);
  return b;
}

void addKey(Program& p, int line, const Stroke& s, unsigned keyWait, std::string label) {
  Step press;
  press.kind = Step::Kind::Press;
  press.report = pressReport(s.modifiers, {s.usage});
  press.afterMs = keyWait;
  press.line = line;
  press.label = std::move(label);
  Step release;
  release.kind = Step::Kind::Release;
  release.afterMs = keyWait;
  release.line = line;
  release.label = "release";
  p.durationMs += 2ULL * keyWait;
  p.steps.push_back(std::move(press));
  p.steps.push_back(std::move(release));
}

}  // namespace

std::string describeReport(const Report& r) {
  if (r == kReleaseAll) return "release";
  std::string out = modNames(r[0]);
  bool any = false;
  for (int i = 2; i < 8; ++i) {
    if (!r[i]) continue;
    if (any) out += "+";
    out += usageName(r[i]);
    any = true;
  }
  if (!any && !out.empty()) out.pop_back();
  return out;
}

Program compile(const Script& script, const Layout& layout) {
  Program p;
  p.layout = layout.id();
  for (const auto& e : script.events) {
    switch (e.kind) {
      case Event::Kind::Text: {
        for (std::size_t i = 0; i < e.text.size(); ++i) {
          char32_t c = e.text[i];
          const auto* strokes = layout.find(c);
          if (!strokes) {
            // Column inside the TYPE argument (characters, 1-based).
            p.diagnostics.push_back({Diagnostic::Level::Error, e.line, static_cast<int>(i) + 1,
                                     Message{"script.diag.missing_char",
                                             {{"line", std::to_string(e.line)},
                                              {"column", std::to_string(i + 1)},
                                              {"char", encodeUtf8(std::u32string(1, c))},
                                              {"layout", layout.id()}}}});
            continue;
          }
          std::string ch = encodeUtf8(std::u32string(1, c));
          if (c == ' ') ch = "SPACE";
          if (c == '\t') ch = "TAB";
          for (const auto& s : *strokes) addKey(p, e.line, s, e.keyWaitMs, ch + " (" + strokeName(s) + ")");
        }
        break;
      }
      case Event::Kind::Chord: {
        std::uint8_t mods = e.modifiers;
        std::vector<std::uint8_t> usages;
        bool bad = false;
        for (const auto& k : e.keys) {
          if (k.usage) {
            usages.push_back(k.usage);
            continue;
          }
          const auto* strokes = layout.find(k.ch);
          if (!strokes || strokes->size() != 1) {
            p.diagnostics.push_back({Diagnostic::Level::Error, e.line, 0,
                                     Message{"script.diag.missing_key",
                                             {{"line", std::to_string(e.line)},
                                              {"char", encodeUtf8(std::u32string(1, k.ch))},
                                              {"layout", layout.id()}}}});
            bad = true;
            continue;
          }
          mods |= strokes->front().modifiers;
          usages.push_back(strokes->front().usage);
        }
        if (bad) break;
        Step press;
        press.kind = Step::Kind::Press;
        press.report = pressReport(mods, usages);
        press.afterMs = e.keyWaitMs;
        press.line = e.line;
        press.label = describeReport(press.report);
        Step release;
        release.kind = Step::Kind::Release;
        release.afterMs = e.keyWaitMs;
        release.line = e.line;
        release.label = "release";
        p.durationMs += 2ULL * e.keyWaitMs;
        p.steps.push_back(std::move(press));
        p.steps.push_back(std::move(release));
        break;
      }
      case Event::Kind::Wait: {
        Step w;
        w.kind = Step::Kind::Wait;
        w.afterMs = e.ms;
        w.line = e.line;
        w.label = std::to_string(e.ms) + " ms";
        p.durationMs += e.ms;
        p.steps.push_back(std::move(w));
        break;
      }
    }
  }
  if (!p.ok()) {
    p.steps.clear();
    p.durationMs = 0;
  }
  return p;
}

bool SimulatorOutput::send(const Report& r) {
  reports_.push_back(r);
  // A key counts when it goes down: compare with the previous report.
  for (int i = 2; i < 8; ++i) {
    std::uint8_t u = r[i];
    if (!u || std::find(down_.begin() + 2, down_.end(), u) != down_.end()) continue;
    Stroke s{static_cast<std::uint8_t>(r[0] & (kShift | kAltGr | kAlt | kCtrl | kRightShift)), u};
    if (s.modifiers & kRightShift) s.modifiers = static_cast<std::uint8_t>((s.modifiers & ~kRightShift) | kShift);
    bool combo = (r[0] & (kCtrl | kRightCtrl | kGui | kRightGui)) || (r[0] & kAlt);
    if (!combo) {
      std::vector<Stroke> seq = pending_;
      seq.push_back(s);
      if (auto c = layout_.charFor(seq)) {
        received_ += encodeUtf8(std::u32string(1, *c));
        pending_.clear();
        continue;
      }
      if (pending_.empty() && layout_.startsSequence(s)) {
        pending_.push_back(s);
        continue;
      }
      pending_.clear();
      if (u == 0x28) {
        received_ += "\n";
        continue;
      }
    }
    Report one{};
    one[0] = r[0];
    one[2] = u;
    received_ += "[" + describeReport(one) + "]";
  }
  down_ = r;
  return true;
}

const char* stopReasonId(StopReason r) {
  switch (r) {
    case StopReason::None: return "none";
    case StopReason::User: return "user";
    case StopReason::OutputError: return "output_error";
    case StopReason::Disconnected: return "disconnected";
    case StopReason::Exit: return "exit";
    case StopReason::NotAllowed: return "not_allowed";
    case StopReason::FocusLost: return "focus_lost";
    case StopReason::Sleep: return "sleep";
  }
  return "none";
}

Player::Player(const Program& program, KeyboardOutput& out) : program_(program), out_(out) {}

int Player::line() const {
  if (program_.steps.empty()) return 0;
  return program_.steps[std::min(pos_, program_.steps.size() - 1)].line;
}

bool Player::deliver(const Report& r) {
  bool ok = out_.send(r);
  if (ok) {
    lastReleased_ = r == kReleaseAll;
    keyDown_ = !lastReleased_;
  }
  return ok;
}

void Player::fail(StopReason reason) {
  // Same path as stop: try to release everything, whatever happened.
  out_.send(kReleaseAll);
  lastReleased_ = true;
  keyDown_ = false;
  state_ = PlayerState::Failed;
  reason_ = reason;
}

void Player::start(std::uint64_t nowMs) {
  if (state_ != PlayerState::Ready) return;
  startedAt_ = nowMs;
  nextAt_ = nowMs;
  state_ = PlayerState::Running;
  if (program_.steps.empty()) state_ = PlayerState::Finished;
}

bool Player::runOne(std::uint64_t nowMs) {
  if (!out_.connected()) {
    fail(StopReason::Disconnected);
    return false;
  }
  const Step& s = program_.steps[pos_];
  if (s.kind != Step::Kind::Wait && !deliver(s.kind == Step::Kind::Release ? kReleaseAll : s.report)) {
    fail(StopReason::OutputError);
    return false;
  }
  ++pos_;
  nextAt_ = nowMs + s.afterMs;
  elapsed_ = nowMs - startedAt_;
  return true;
}

void Player::tick(std::uint64_t nowMs) {
  if (state_ != PlayerState::Running) return;
  if (!out_.connected()) {
    fail(StopReason::Disconnected);
    return;
  }
  // At most a few steps per tick, so a stop between two ticks is never late.
  for (int n = 0; n < 4 && state_ == PlayerState::Running && nowMs >= nextAt_; ++n) {
    if (pos_ >= program_.steps.size()) {
      if (keyDown_ && !deliver(kReleaseAll)) {
        fail(StopReason::OutputError);
        return;
      }
      state_ = PlayerState::Finished;
      return;
    }
    if (!runOne(nowMs)) return;
  }
  if (state_ == PlayerState::Running && pos_ >= program_.steps.size() && nowMs >= nextAt_) {
    if (keyDown_ && !deliver(kReleaseAll)) {
      fail(StopReason::OutputError);
      return;
    }
    state_ = PlayerState::Finished;
  }
}

void Player::pause() {
  if (state_ != PlayerState::Running) return;
  if (keyDown_ && !deliver(kReleaseAll)) {
    fail(StopReason::OutputError);
    return;
  }
  // A press that was due to be released: skip forward to after its release.
  if (pos_ < program_.steps.size() && program_.steps[pos_].kind == Step::Kind::Release) ++pos_;
  state_ = PlayerState::Paused;
}

void Player::resume(std::uint64_t nowMs) {
  if (state_ != PlayerState::Paused) return;
  nextAt_ = nowMs;
  state_ = PlayerState::Running;
}

void Player::step(std::uint64_t nowMs) {
  if (state_ == PlayerState::Ready) {
    startedAt_ = nowMs;
    state_ = PlayerState::Paused;
  }
  if (state_ != PlayerState::Paused) return;
  if (pos_ >= program_.steps.size()) {
    state_ = PlayerState::Finished;
    return;
  }
  bool press = program_.steps[pos_].kind == Step::Kind::Press;
  if (!runOne(nowMs)) return;
  if (press && pos_ < program_.steps.size() && program_.steps[pos_].kind == Step::Kind::Release && !runOne(nowMs))
    return;
  if (pos_ >= program_.steps.size()) state_ = PlayerState::Finished;
}

void Player::stop(StopReason reason) {
  if (ended()) return;
  // Always one all-zero report, even if no key is down: a host that missed a release
  // gets it now.
  bool ok = out_.send(kReleaseAll);
  lastReleased_ = true;
  keyDown_ = false;
  state_ = ok ? PlayerState::Stopped : PlayerState::Failed;
  reason_ = ok ? reason : StopReason::OutputError;
}

std::uint64_t hashScript(std::string_view source) {
  std::uint64_t h = 1469598103934665603ULL;
  for (unsigned char c : source) {
    h ^= c;
    h *= 1099511628211ULL;
  }
  return h;
}

namespace {
bool sameSummary(const RunSummary& a, const RunSummary& b) {
  return a.scriptId == b.scriptId && a.scriptHash == b.scriptHash && a.lines == b.lines &&
         a.durationMs == b.durationMs && a.layout == b.layout && a.builtIn == b.builtIn;
}
}  // namespace

RunPermit RunGate::confirm(const RunSummary& s) { return RunPermit(s, nextSerial_++); }

bool RunGate::open(RunPermit permit, const RunSummary& now) {
  if (open_ || permit.serial_ == 0 || permit.serial_ >= nextSerial_) return false;
  if (std::find(used_.begin(), used_.end(), permit.serial_) != used_.end()) return false;
  if (!sameSummary(permit.summary_, now)) return false;
  used_.push_back(permit.serial_);
  openSerial_ = permit.serial_;
  open_ = true;
  return true;
}

void RunGate::finish() {
  if (open_) inner_.send(kReleaseAll);
  open_ = false;
  openSerial_ = 0;
}

bool RunGate::send(const Report& r) {
  // The release is always allowed: it can only make things safer.
  if (r == kReleaseAll) return inner_.send(r);
  if (!open_) {
    ++refused_;
    return false;
  }
  return inner_.send(r);
}

}  // namespace faina::script
