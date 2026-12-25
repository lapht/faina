// SPDX-License-Identifier: GPL-3.0-or-later
// USB Script Studio app logic: library (#22), editor document (#21), runner (#20) and
// safety (#23).
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

#include "faina/app/script_runner.hpp"
#include "faina/app/script_studio.hpp"
#include "faina/app/settings.hpp"
#include "faina/app/storage.hpp"

using namespace faina;
using namespace faina::app;
namespace fs = std::filesystem;

namespace {

std::string tempDir() {
  static int n = 0;
  auto p = fs::temp_directory_path() / ("faina-studio-" + std::to_string(::getpid()) + "-" + std::to_string(n++));
  fs::remove_all(p);
  fs::create_directories(p);
  return p.string();
}

const script::Layout& us() {
  static script::Layout l = [] {
    std::ifstream in(std::string(FAINA_SOURCE_DIR) + "/data/layouts/en-US.json");
    std::stringstream ss;
    ss << in.rdbuf();
    return script::Layout::parse(ss.str()).value();
  }();
  return l;
}

// A USB keyboard that becomes ready when told and records every report.
class FakeDevice : public KeyboardDevice {
 public:
  UsbStatus open() override {
    opens++;
    st_.state = UsbState::Waiting;
    return st_;
  }
  void close() override {
    closes++;
    if (st_.state == UsbState::Ready) reports.push_back(script::kReleaseAll);
    st_.state = UsbState::Closed;
  }
  void service() override {
    if (st_.state == UsbState::Waiting && hostPresent) st_.state = UsbState::Ready;
    if (st_.state == UsbState::Ready && !hostPresent) st_.state = UsbState::Waiting;
  }
  UsbStatus status() const override { return st_; }
  bool send(const script::Report& r) override {
    std::lock_guard<std::mutex> l(mu);
    reports.push_back(r);
    return st_.state == UsbState::Ready;
  }
  bool connected() const override { return st_.state == UsbState::Ready; }
  std::vector<script::Report> copy() {
    std::lock_guard<std::mutex> l(mu);
    return reports;
  }
  std::atomic<bool> hostPresent{false};
  std::atomic<int> opens{0}, closes{0};
  std::vector<script::Report> reports;
  std::mutex mu;

 private:
  UsbStatus st_;
};

template <class F>
bool waitFor(F f, int ms = 3000) {
  for (int i = 0; i < ms; ++i) {
    if (f()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return f();
}

struct Prepared {
  std::string src;
  script::Script parsed;
  script::Program program;
  script::RunSummary summary;
};

Prepared prepare(const std::string& src) {
  Prepared p{src, script::parse(src), {}, {}};
  p.program = script::compile(p.parsed, us());
  p.summary = {"test.txt", script::hashScript(src), p.parsed.stats.lines, p.program.durationMs, "en-US", false};
  return p;
}

}  // namespace

// ---- library ------------------------------------------------------------------------

TEST(StudioLibrary, NamesAndFiles) {
  EXPECT_EQ(cleanScriptName("hello"), "hello.txt");
  EXPECT_EQ(cleanScriptName("  my script.ducky "), "my script.ducky");
  EXPECT_EQ(cleanScriptName("../etc/passwd"), "");
  EXPECT_EQ(cleanScriptName("a/b.txt"), "");
  EXPECT_EQ(cleanScriptName(".hidden.txt"), "");
  EXPECT_EQ(cleanScriptName("x\x1b.txt"), "");
  EXPECT_EQ(cleanScriptName(std::string(60, 'a')), "");
  EXPECT_EQ(cleanScriptName(""), "");

  std::string d = tempDir();
  EXPECT_TRUE(personalScripts(d).empty());
  ASSERT_TRUE(saveScript(d, "b.txt", "TYPE b\n"));
  ASSERT_TRUE(saveScript(d, "a.ducky", "STRING a\n"));
  EXPECT_FALSE(saveScript(d, "../x.txt", "no"));
  { std::ofstream(scriptsDir(d) + "/notes.md") << "ignored"; }
  auto list = personalScripts(d);
  ASSERT_EQ(list.size(), 2u);
  EXPECT_EQ(list[0].id, "a.ducky");
  EXPECT_FALSE(list[0].builtIn);
  EXPECT_EQ(uniqueScriptName(d, "b.txt"), "b (2).txt");
  EXPECT_EQ(uniqueScriptName(d, "B.TXT"), "B (2).TXT");
  EXPECT_EQ(uniqueScriptName(d, "c"), "c.txt");
  auto r = readScript(list[1].path);
  ASSERT_TRUE(r.ok());
  EXPECT_EQ(r.value(), "TYPE b\n");
  EXPECT_TRUE(deleteScript(d, "b.txt"));
  EXPECT_EQ(personalScripts(d).size(), 1u);
}

TEST(StudioLibrary, OversizedAndMissingFilesAreErrors) {
  std::string d = tempDir();
  ensureDir(scriptsDir(d));
  { std::ofstream(scriptsDir(d) + "/big.txt") << std::string(70 * 1024, 'a'); }
  auto r = readScript(scriptsDir(d) + "/big.txt");
  ASSERT_FALSE(r.ok());
  EXPECT_EQ(r.error().id, "studio.error.too_big");
  EXPECT_EQ(readScript(scriptsDir(d) + "/none.txt").error().id, "studio.error.unreadable");
  EXPECT_EQ(readScript(scriptsDir(d)).error().id, "studio.error.unreadable");  // a folder
}

TEST(StudioLibrary, BuiltInExamplesParseAndHaveTexts) {
  auto list = builtInScripts(std::string(FAINA_SOURCE_DIR) + "/content");
  ASSERT_GE(list.size(), 3u);
  auto layouts = script::loadLayouts(std::string(FAINA_SOURCE_DIR) + "/data/layouts");
  for (const auto& e : list) {
    EXPECT_TRUE(e.builtIn);
    for (const char* loc : {"en-US", "it"}) {
      EXPECT_TRUE(e.title.count(loc)) << e.id << " " << loc;
      EXPECT_TRUE(e.description.count(loc)) << e.id << " " << loc;
    }
    EXPECT_TRUE(fs::exists(std::string(FAINA_SOURCE_DIR) + "/content/lessons/en-US/" + e.lesson + ".md")) << e.id;
    auto text = readScript(e.path);
    ASSERT_TRUE(text.ok()) << e.path;
    auto parsed = script::parse(text.value());
    EXPECT_TRUE(parsed.ok()) << e.id;
    EXPECT_EQ(parsed.warningCount(), 0u) << e.id;
    EXPECT_TRUE(isSafeLab(e, parsed)) << e.id << " must fit the Safe Lab limits";
    bool layoutFound = false;
    for (const auto& l : layouts)
      if (l.id() == e.layout) {
        layoutFound = true;
        EXPECT_TRUE(script::compile(parsed, l).ok()) << e.id << " on " << l.id();
      }
    EXPECT_TRUE(layoutFound) << e.id;
    // Harmless by construction: no GUI/Ctrl+Alt combinations that open things, no Enter
    // after a command line. Built-ins only type into an editor.
    for (const auto& ev : parsed.events)
      if (ev.kind == script::Event::Kind::Chord) EXPECT_FALSE(ev.modifiers & (script::kGui | script::kAlt)) << e.id;
  }
}

// ---- document -----------------------------------------------------------------------

TEST(StudioDoc, EditUndoRedo) {
  ScriptDoc d("TYPE a\r\nWAIT 10\n");
  ASSERT_EQ(d.size(), 2u);
  EXPECT_EQ(d.lines()[0], "TYPE a");
  EXPECT_FALSE(d.dirty());
  EXPECT_TRUE(d.insert(1, "PRESS ENTER"));
  EXPECT_TRUE(d.duplicate(0));
  EXPECT_TRUE(d.moveDown(0));
  EXPECT_TRUE(d.replace(3, "WAIT 20"));
  EXPECT_EQ(d.text(), "TYPE a\nTYPE a\nPRESS ENTER\nWAIT 20\n");
  EXPECT_TRUE(d.remove(2));
  EXPECT_TRUE(d.dirty());
  EXPECT_TRUE(d.undo());
  EXPECT_TRUE(d.undo());
  EXPECT_EQ(d.text(), "TYPE a\nTYPE a\nPRESS ENTER\nWAIT 10\n");
  EXPECT_TRUE(d.redo());
  EXPECT_EQ(d.lines()[3], "WAIT 20");
  EXPECT_FALSE(d.moveUp(0));
  EXPECT_FALSE(d.moveDown(3));
  EXPECT_FALSE(d.remove(9));
  EXPECT_FALSE(d.insert(0, "two\nlines"));
  EXPECT_FALSE(d.insert(0, std::string(3000, 'a')));
  EXPECT_EQ(d.find("enter", 0), std::optional<std::size_t>(2));
  EXPECT_EQ(d.find("type", 2), std::optional<std::size_t>(0));  // wraps
  EXPECT_FALSE(d.find("nope", 0));
  for (int i = 0; i < 150; ++i) d.insert(0, "# x");
  int undos = 0;
  while (d.undo()) ++undos;
  EXPECT_EQ(undos, static_cast<int>(ScriptDoc::kUndoDepth));
}

TEST(StudioDoc, AutosaveSurvivesAndKinds) {
  std::string d = tempDir();
  ScriptDoc doc("");
  doc.insert(0, "TYPE hi");
  ASSERT_TRUE(saveScript(d, "auto.txt", doc.text()));
  doc.markSaved();
  EXPECT_FALSE(doc.dirty());
  // A power loss during the next save leaves the .tmp; the reader takes the main file.
  { std::ofstream(scriptsDir(d) + "/auto.txt.tmp") << "TYPE half"; }
  EXPECT_EQ(readScript(scriptsDir(d) + "/auto.txt").value(), "TYPE hi\n");
  EXPECT_EQ(lineKind("# c"), "comment");
  EXPECT_EQ(lineKind("REM c"), "comment");
  EXPECT_EQ(lineKind("type x"), "text");
  EXPECT_EQ(lineKind("PRESS CTRL+S"), "key");
  EXPECT_EQ(lineKind("ENTER"), "key");
  EXPECT_EQ(lineKind("WAIT 1"), "wait");
  EXPECT_EQ(lineKind("KEY_WAIT 30"), "setting");
  EXPECT_EQ(lineKind("REPEAT 2"), "repeat");
  EXPECT_EQ(lineKind("FOO"), "unknown");
  EXPECT_EQ(lineKind("  "), "empty");
}

TEST(StudioSettings, ScriptFieldsRoundTripAndDeleteAllRemovesScripts) {
  Settings s;
  s.scriptIntro = kScriptIntroVersion;
  s.scriptLayout = "it-IT";
  auto back = settingsFromJson(settingsToJson(s));
  ASSERT_TRUE(back);
  EXPECT_EQ(back->scriptIntro, kScriptIntroVersion);
  EXPECT_EQ(back->scriptLayout, "it-IT");
  EXPECT_FALSE(settingsFromJson(R"({"schema":1,"script_layout":"../x"})"));
  std::string d = tempDir();
  saveScript(d, "a.txt", "TYPE a\n");
  EXPECT_TRUE(deleteAppData(d));
  EXPECT_TRUE(personalScripts(d).empty());
}

// ---- runner and safety ----------------------------------------------------------------

TEST(StudioRunner, NeverOpensOrRunsByItself) {
  FakeDevice dev;
  dev.hostPresent = true;  // a cable is plugged in
  {
    ScriptRunner r(dev);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    EXPECT_EQ(dev.opens, 0);  // the USB service opens only on connect()
    EXPECT_EQ(r.snapshot().usb.state, UsbState::Closed);
    r.connect();
    ASSERT_TRUE(waitFor([&] { return r.snapshot().usb.state == UsbState::Ready; }));
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    EXPECT_TRUE(dev.copy().empty());  // ready, but nothing sent without a run
    EXPECT_FALSE(r.snapshot().running);
  }
  EXPECT_EQ(dev.closes, 1);
}

TEST(StudioRunner, RunNeedsAPermitForThatScript) {
  FakeDevice dev;
  dev.hostPresent = true;
  ScriptRunner r(dev);
  r.connect();
  ASSERT_TRUE(waitFor([&] { return r.snapshot().usb.state == UsbState::Ready; }));
  auto a = prepare("TYPE abc\n");
  auto b = prepare("TYPE xyz\n");
  // A permit for another script does not start this one.
  EXPECT_FALSE(r.start(a.program, r.confirm(b.summary), a.summary));
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  EXPECT_TRUE(dev.copy().empty());
  // The right permit runs it to the end, ending released.
  ASSERT_TRUE(r.start(a.program, r.confirm(a.summary), a.summary));
  ASSERT_TRUE(waitFor([&] { return r.snapshot().player == script::PlayerState::Finished; }));
  auto reps = dev.copy();
  EXPECT_EQ(reps.size(), a.program.steps.size() + 1);  // + the release when the run ends
  EXPECT_EQ(reps.back(), script::kReleaseAll);
  EXPECT_EQ(r.snapshot().refused, 0u);
}

TEST(StudioRunner, StopUnplugAndExitLeaveNoKeyDown) {
  auto p = prepare("KEY_WAIT 50\nTYPE abcdefghij\n");
  {
    // Stop in the middle.
    FakeDevice dev;
    dev.hostPresent = true;
    ScriptRunner r(dev);
    r.connect();
    ASSERT_TRUE(waitFor([&] { return r.snapshot().usb.state == UsbState::Ready; }));
    ASSERT_TRUE(r.start(p.program, r.confirm(p.summary), p.summary));
    ASSERT_TRUE(waitFor([&] { return r.snapshot().position >= 3; }));
    r.stop();
    ASSERT_TRUE(waitFor([&] { return !r.snapshot().running; }));
    EXPECT_EQ(r.snapshot().player, script::PlayerState::Stopped);
    EXPECT_EQ(dev.copy().back(), script::kReleaseAll);
    EXPECT_FALSE(r.snapshot().keyDown);
  }
  {
    // Cable pulled during a run.
    FakeDevice dev;
    dev.hostPresent = true;
    ScriptRunner r(dev);
    r.connect();
    ASSERT_TRUE(waitFor([&] { return r.snapshot().usb.state == UsbState::Ready; }));
    ASSERT_TRUE(r.start(p.program, r.confirm(p.summary), p.summary));
    ASSERT_TRUE(waitFor([&] { return r.snapshot().position >= 2; }));
    dev.hostPresent = false;
    ASSERT_TRUE(waitFor([&] { return !r.snapshot().running; }));
    EXPECT_EQ(r.snapshot().player, script::PlayerState::Failed);
    EXPECT_EQ(r.snapshot().reason, script::StopReason::Disconnected);
    EXPECT_EQ(dev.copy().back(), script::kReleaseAll);
  }
  {
    // The app closes during a run: the destructor stops it before closing USB.
    FakeDevice dev;
    dev.hostPresent = true;
    {
      ScriptRunner r(dev);
      r.connect();
      ASSERT_TRUE(waitFor([&] { return r.snapshot().usb.state == UsbState::Ready; }));
      ASSERT_TRUE(r.start(p.program, r.confirm(p.summary), p.summary));
      ASSERT_TRUE(waitFor([&] { return r.snapshot().position >= 1; }));
    }
    auto reps = dev.copy();
    EXPECT_EQ(reps.back(), script::kReleaseAll);
    EXPECT_EQ(dev.closes, 1);
  }
}

TEST(StudioRunner, FocusLostAndSleepStopFromTheRunnerThread) {
  // Decision 0030: the runner stops a run by itself, without the UI thread.
  auto p = prepare("KEY_WAIT 50\nTYPE abcdefghijklmnop\n");
  {
    FakeDevice dev;
    dev.hostPresent = true;
    std::atomic<bool> focus{true};
    RunnerGuard g;
    g.inFocus = [&] { return focus.load(); };
    ScriptRunner r(dev, g);
    r.connect();
    ASSERT_TRUE(waitFor([&] { return r.snapshot().usb.state == UsbState::Ready; }));
    ASSERT_TRUE(r.start(p.program, r.confirm(p.summary), p.summary));
    ASSERT_TRUE(waitFor([&] { return r.snapshot().position >= 2; }));
    focus = false;  // HOME
    ASSERT_TRUE(waitFor([&] { return !r.snapshot().running; }));
    EXPECT_EQ(r.snapshot().reason, script::StopReason::FocusLost);
    EXPECT_EQ(dev.copy().back(), script::kReleaseAll);
    EXPECT_FALSE(r.snapshot().keyDown);
    // Out of focus, a new run is stopped before it types anything.
    auto before = dev.copy().size();
    ASSERT_TRUE(r.start(p.program, r.confirm(p.summary), p.summary));
    ASSERT_TRUE(waitFor([&] { return !r.snapshot().running; }));
    auto reps = dev.copy();
    ASSERT_GT(reps.size(), before);
    for (std::size_t i = before; i < reps.size(); ++i) EXPECT_EQ(reps[i], script::kReleaseAll) << i;  // releases only
  }
  for (bool wallJump : {true, false}) {
    // Sleep: the wall clock jumps ahead of the monotonic one, or the monotonic one jumps.
    FakeDevice dev;
    dev.hostPresent = true;
    std::atomic<std::uint64_t> mono{1000};
    std::atomic<std::int64_t> wall{1700000000};
    std::atomic<bool> tickClock{true};
    RunnerGuard g;
    g.monoMs = [&] { return tickClock ? mono.fetch_add(1) : mono.load(); };
    g.wallUnix = [&] { return wall.load(); };
    ScriptRunner r(dev, g);
    r.connect();
    ASSERT_TRUE(waitFor([&] { return r.snapshot().usb.state == UsbState::Ready; }));
    ASSERT_TRUE(r.start(p.program, r.confirm(p.summary), p.summary));
    ASSERT_TRUE(waitFor([&] { return r.snapshot().position >= 2; }));
    if (wallJump) wall += 60;
    else mono += 60000;
    ASSERT_TRUE(waitFor([&] { return !r.snapshot().running; }));
    EXPECT_EQ(r.snapshot().reason, script::StopReason::Sleep) << wallJump;
    EXPECT_EQ(dev.copy().back(), script::kReleaseAll);
  }
  {
    // The resume hook and the UI pass their own reason; the first stop wins.
    FakeDevice dev;
    dev.hostPresent = true;
    ScriptRunner r(dev);
    r.connect();
    ASSERT_TRUE(waitFor([&] { return r.snapshot().usb.state == UsbState::Ready; }));
    ASSERT_TRUE(r.start(p.program, r.confirm(p.summary), p.summary));
    ASSERT_TRUE(waitFor([&] { return r.snapshot().position >= 1; }));
    r.stop(script::StopReason::Sleep);
    r.stop();
    ASSERT_TRUE(waitFor([&] { return !r.snapshot().running; }));
    EXPECT_EQ(r.snapshot().reason, script::StopReason::Sleep);
  }
}

TEST(StudioRunner, UnavailableDevice) {
  UnavailableDevice pc("studio.usb.detail.pc");
  ScriptRunner r(pc);
  r.connect();
  ASSERT_TRUE(waitFor([&] { return r.snapshot().usb.state == UsbState::Unsupported; }));
  auto p = prepare("TYPE a\n");
  EXPECT_FALSE(r.start(p.program, r.confirm(p.summary), p.summary));
  EXPECT_EQ(std::string(usbStateId(UsbState::Busy)), "busy");
}
