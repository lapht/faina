// SPDX-License-Identifier: GPL-3.0-or-later
// USB Script Studio: language (#17), layouts (#18), engine and stop (#19), gate (#23).
#include <gtest/gtest.h>

#include <fstream>
#include <sstream>

#include "faina/keyboard_layout.hpp"
#include "faina/script.hpp"
#include "faina/script_engine.hpp"

using namespace faina::script;

namespace {

std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

const Layout& layout(const std::string& id) {
  static std::map<std::string, Layout> cache;
  auto it = cache.find(id);
  if (it == cache.end()) {
    auto r = Layout::parse(readFile(std::string(FAINA_SOURCE_DIR) + "/data/layouts/" + id + ".json"));
    EXPECT_TRUE(r.ok()) << id << ": " << (r.ok() ? "" : r.error().id);
    it = cache.emplace(id, r.value()).first;
  }
  return it->second;
}

bool hasDiag(const Script& s, const std::string& id, int line = -1) {
  for (const auto& d : s.diagnostics)
    if (d.message.id == "script.diag." + id && (line < 0 || d.line == line)) return true;
  return false;
}

std::string simulate(const std::string& src, const std::string& layoutId) {
  auto s = parse(src);
  EXPECT_TRUE(s.ok());
  auto p = compile(s, layout(layoutId));
  EXPECT_TRUE(p.ok());
  SimulatorOutput sim(layout(layoutId));
  Player pl(p, sim);
  std::uint64_t t = 0;
  pl.start(t);
  while (!pl.ended() && t < 10'000'000) pl.tick(t += 10);
  EXPECT_EQ(pl.state(), PlayerState::Finished);
  EXPECT_FALSE(sim.keysDown());
  return sim.received();
}

// Counts reports and can fail or disconnect on demand.
class FakeOutput : public KeyboardOutput {
 public:
  bool send(const Report& r) override {
    reports.push_back(r);
    if (failAt && reports.size() >= failAt) return false;
    return true;
  }
  bool connected() const override { return link; }
  std::vector<Report> reports;
  std::size_t failAt = 0;
  bool link = true;
};

}  // namespace

// ---- language ---------------------------------------------------------------------

TEST(ScriptParse, Commands) {
  auto s = parse("# comment\nTYPE Hello, world\nPRESS CTRL+S\nWAIT 500\nTYPELN ok\n");
  ASSERT_TRUE(s.ok());
  ASSERT_EQ(s.events.size(), 5u);
  EXPECT_EQ(s.events[0].kind, Event::Kind::Text);
  EXPECT_EQ(s.events[0].text, U"Hello, world");
  EXPECT_EQ(s.events[0].line, 2);
  EXPECT_EQ(s.events[1].kind, Event::Kind::Chord);
  EXPECT_EQ(s.events[1].modifiers, kCtrl);
  ASSERT_EQ(s.events[1].keys.size(), 1u);
  EXPECT_EQ(s.events[1].keys[0].ch, U's');
  EXPECT_EQ(s.events[2].kind, Event::Kind::Wait);
  EXPECT_EQ(s.events[2].ms, 500u);
  EXPECT_EQ(s.events[4].keys[0].usage, 0x28);  // TYPELN ends with Enter
  EXPECT_FALSE(s.compat);
  EXPECT_EQ(s.stats.commands, 4u);
  EXPECT_EQ(s.stats.lines, 5u);
}

TEST(ScriptParse, TypeKeepsSpacesAndAccents) {
  auto s = parse("TYPE   two  spaces è\n");
  ASSERT_TRUE(s.ok());
  EXPECT_EQ(s.events[0].text, U"  two  spaces è");
}

TEST(ScriptParse, CompatibleSubset) {
  auto s = parse("REM hi\r\nDEFAULT_DELAY 100\r\nDELAY 200\r\nSTRING abc\r\nGUI r\r\nCTRL ALT DELETE\r\nENTER\r\nSTRINGLN x\r\n");
  ASSERT_TRUE(s.ok()) << s.diagnostics.size();
  EXPECT_TRUE(s.compat);
  EXPECT_EQ(s.settings.lineWaitMs, 100u);
  // GUI r is the R key with GUI, not Shift+R
  bool found = false;
  for (const auto& e : s.events)
    if (e.kind == Event::Kind::Chord && e.modifiers == kGui) {
      EXPECT_EQ(e.keys[0].ch, U'r');
      found = true;
    }
  EXPECT_TRUE(found);
  // LINE_WAIT appears as a wait after each command
  std::size_t waits = 0;
  for (const auto& e : s.events)
    if (e.kind == Event::Kind::Wait && e.ms == 100) ++waits;
  EXPECT_EQ(waits, 6u);
}

TEST(ScriptParse, UnsupportedAndUnknownAreErrorsWithLine) {
  auto s = parse("TYPE a\nATTACKMODE HID\nIF TRUE\nFOO bar\nTYPE b\n");
  EXPECT_FALSE(s.ok());
  EXPECT_TRUE(hasDiag(s, "unsupported", 2));
  EXPECT_TRUE(hasDiag(s, "unsupported", 3));
  EXPECT_TRUE(hasDiag(s, "unknown_command", 4));
  EXPECT_TRUE(s.events.empty());  // nothing of a script with errors can run
  for (const auto& d : s.diagnostics) EXPECT_EQ(faina::paramValue(d.message.params, "line"), std::to_string(d.line));
}

TEST(ScriptParse, Repeat) {
  auto s = parse("TYPE ab\nREPEAT 3\n");
  ASSERT_TRUE(s.ok());
  EXPECT_EQ(s.events.size(), 4u);
  EXPECT_EQ(s.stats.typedChars, 8u);
  EXPECT_EQ(s.events[3].line, 2);
  EXPECT_TRUE(hasDiag(parse("REPEAT 2\n"), "repeat_nothing", 1));
  EXPECT_TRUE(hasDiag(parse("TYPE a\nREPEAT 0\n"), "bad_number", 2));
  EXPECT_TRUE(hasDiag(parse("TYPE a\nREPEAT 1001\n"), "repeat_too_high", 2));
  EXPECT_TRUE(hasDiag(parse("TYPE a\nREPEAT 51\n"), "repeat_high", 2));
}

TEST(ScriptParse, Delays) {
  EXPECT_TRUE(hasDiag(parse("WAIT 60001\n"), "wait_too_long", 1));
  EXPECT_TRUE(hasDiag(parse("WAIT x\n"), "bad_number", 1));
  EXPECT_TRUE(hasDiag(parse("WAIT -5\n"), "bad_number", 1));
  EXPECT_TRUE(hasDiag(parse("TYPE a\nWAIT 0\n"), "wait_zero", 2));
  EXPECT_TRUE(hasDiag(parse("TYPE a\nWAIT 15000\n"), "wait_long", 2));
  EXPECT_TRUE(hasDiag(parse("TYPE a\nWAIT 100\n"), "wait_at_end", 2));
  EXPECT_FALSE(hasDiag(parse("WAIT 100\nTYPE a\n"), "wait_at_end"));
  EXPECT_TRUE(hasDiag(parse("WAIT 100\n"), "nothing_typed"));
  EXPECT_TRUE(hasDiag(parse("KEY_WAIT 2\n"), "key_wait_too_low", 1));
  EXPECT_TRUE(hasDiag(parse("LINE_WAIT 10001\n"), "setting_too_high", 1));
}

TEST(ScriptParse, Estimate) {
  auto s = parse("KEY_WAIT 10\nTYPE abc\nWAIT 1000\n");
  ASSERT_TRUE(s.ok());
  EXPECT_EQ(s.stats.estimatedMs, 3u * 2 * 10 + 1000);
  EXPECT_EQ(s.events[0].keyWaitMs, 10u);
}

TEST(ScriptParse, HardLimits) {
  Limits lim;
  EXPECT_TRUE(hasDiag(parse(std::string(lim.maxBytes + 1, 'a'), lim), "file_too_big"));
  EXPECT_TRUE(hasDiag(parse("TYPE " + std::string(lim.maxLineBytes, 'a')), "line_too_long", 1));
  std::string many;
  for (std::size_t i = 0; i < lim.maxLines + 1; ++i) many += "# x\n";
  EXPECT_TRUE(hasDiag(parse(many), "too_many_lines"));
  // Expansion: 1000 x 1000 characters is over the typed-character limit.
  EXPECT_TRUE(hasDiag(parse("KEY_WAIT 5\nTYPE " + std::string(1000, 'a') + "\nREPEAT 1000\n"), "too_much_text"));
  // Time: 1000 x 60 s is over 10 minutes.
  EXPECT_TRUE(hasDiag(parse("TYPE a\nWAIT 60000\nREPEAT 1000\n"), "too_long"));
  EXPECT_TRUE(hasDiag(parse(std::string("TYPE a\0b", 8)), "binary"));
  Limits small;
  small.maxEvents = 3;
  EXPECT_TRUE(hasDiag(parse("TYPE a\nREPEAT 10\n", small), "too_many_events"));
}

TEST(ScriptParse, HostileText) {
  EXPECT_TRUE(hasDiag(parse("TYPE a\x1b[2Jb\n"), "control_char", 1));
  EXPECT_TRUE(hasDiag(parse("TYPE \xe2\x80\xae" "abc\n"), "control_char", 1));  // RLO
  EXPECT_TRUE(hasDiag(parse("TYPE \xff\xfe\n"), "bad_utf8", 1));
  EXPECT_TRUE(hasDiag(parse("PRESS CTRL+NOPE\n"), "unknown_key", 1));
  EXPECT_TRUE(hasDiag(parse("PRESS\n"), "press_empty", 1));
  EXPECT_TRUE(hasDiag(parse("PRESS a b c d e f g\n"), "too_many_keys", 1));
  EXPECT_TRUE(parse("\xEF\xBB\xBFTYPE bom\n").ok());
  EXPECT_TRUE(hasDiag(parse(""), "empty"));
}

TEST(ScriptKeys, NamesAndAliases) {
  EXPECT_EQ(namedKeyUsage("enter"), 0x28);
  EXPECT_EQ(namedKeyUsage("RETURN"), 0x28);
  EXPECT_EQ(namedKeyUsage("F12"), 0x45);
  EXPECT_EQ(namedKeyUsage("UPARROW"), 0x52);
  EXPECT_EQ(namedKeyUsage("x"), 0);
  EXPECT_EQ(modifierBit("command"), kGui);
  EXPECT_EQ(modifierBit("ALTGR"), kAltGr);
  EXPECT_EQ(modifierBit("ENTER"), 0);
  for (const auto& k : namedKeys()) EXPECT_EQ(namedKeyUsage(k.name), k.usage) << k.name;
}

TEST(ScriptUtf8, RoundTrip) {
  std::u32string out;
  int bad = 0;
  ASSERT_TRUE(decodeUtf8("aè€😀", out, bad));
  EXPECT_EQ(out, U"aè€😀");
  EXPECT_EQ(encodeUtf8(out), "aè€😀");
  EXPECT_FALSE(decodeUtf8("\xc0\x80", out, bad));      // overlong
  EXPECT_FALSE(decodeUtf8("\xed\xa0\x80", out, bad));  // surrogate
  EXPECT_FALSE(decodeUtf8("ab\xe2\x82", out, bad));    // truncated
  EXPECT_EQ(bad, 3);
}

// ---- layouts ------------------------------------------------------------------------

TEST(ScriptLayout, EveryPrintableAsciiMappedOrDeclaredMissing) {
  for (const char* id : {"en-US", "it-IT"}) {
    const auto& l = layout(id);
    for (char32_t c = 0x20; c < 0x7F; ++c)
      EXPECT_TRUE(l.find(c) || l.declaredMissing(c)) << id << " U+" << std::hex << static_cast<unsigned>(c);
    ASSERT_NE(l.find(U'\t'), nullptr);
  }
  for (char32_t c = 0x20; c < 0x7F; ++c) EXPECT_NE(layout("en-US").find(c), nullptr);
  EXPECT_TRUE(layout("it-IT").declaredMissing(U'`'));
  EXPECT_TRUE(layout("it-IT").declaredMissing(U'~'));
}

TEST(ScriptLayout, UsAscii) {
  const auto& l = layout("en-US");
  auto one = [&](char32_t c) { return l.find(c)->front(); };
  EXPECT_EQ(one(U'a'), (Stroke{0, 0x04}));
  EXPECT_EQ(one(U'A'), (Stroke{kShift, 0x04}));
  EXPECT_EQ(one(U'@'), (Stroke{kShift, 0x1F}));
  EXPECT_EQ(one(U'"'), (Stroke{kShift, 0x34}));
  EXPECT_EQ(one(U'\\'), (Stroke{0, 0x31}));
  EXPECT_EQ(one(U'~'), (Stroke{kShift, 0x35}));
  EXPECT_EQ(one(U' '), (Stroke{0, 0x2C}));
  EXPECT_EQ(layout("en-US").find(U'è'), nullptr);
}

TEST(ScriptLayout, ItalianKeys) {
  const auto& l = layout("it-IT");
  auto one = [&](char32_t c) { return l.find(c)->front(); };
  // Accented letters on their own keys (PC Italian layout).
  EXPECT_EQ(one(U'è'), (Stroke{0, 0x2F}));
  EXPECT_EQ(one(U'é'), (Stroke{kShift, 0x2F}));
  EXPECT_EQ(one(U'ò'), (Stroke{0, 0x33}));
  EXPECT_EQ(one(U'ç'), (Stroke{kShift, 0x33}));
  EXPECT_EQ(one(U'à'), (Stroke{0, 0x34}));
  EXPECT_EQ(one(U'°'), (Stroke{kShift, 0x34}));
  EXPECT_EQ(one(U'ù'), (Stroke{0, 0x31}));
  EXPECT_EQ(one(U'§'), (Stroke{kShift, 0x31}));
  EXPECT_EQ(one(U'ì'), (Stroke{0, 0x2E}));
  EXPECT_EQ(one(U'£'), (Stroke{kShift, 0x20}));
  EXPECT_EQ(one(U'€'), (Stroke{kAltGr, 0x08}));
  // ASCII that moves on the Italian layout.
  EXPECT_EQ(one(U'@'), (Stroke{kAltGr, 0x33}));
  EXPECT_EQ(one(U'#'), (Stroke{kAltGr, 0x34}));
  EXPECT_EQ(one(U'['), (Stroke{kAltGr, 0x2F}));
  EXPECT_EQ(one(U'{'), (Stroke{kShift | kAltGr, 0x2F}));
  EXPECT_EQ(one(U'"'), (Stroke{kShift, 0x1F}));
  EXPECT_EQ(one(U'/'), (Stroke{kShift, 0x24}));
  EXPECT_EQ(one(U'-'), (Stroke{0, 0x38}));
  EXPECT_EQ(one(U'<'), (Stroke{0, 0x64}));
  EXPECT_EQ(one(U'\\'), (Stroke{0, 0x35}));
}

TEST(ScriptLayout, ParseErrors) {
  EXPECT_FALSE(Layout::parse("nope").ok());
  EXPECT_EQ(Layout::parse(R"({"id":"x","name":{"en-US":"X"},"hosts":{},"chars":{"a":"KeyQQ"}})").error().id,
            "script.layout.bad_stroke");
  EXPECT_EQ(Layout::parse(R"({"id":"x","name":{"en-US":"X"},"hosts":{},"chars":{"a":"KeyA","b":"KeyA"}})").error().id,
            "script.layout.duplicate_stroke");
  EXPECT_EQ(Layout::parse(R"({"id":"x","name":{"en-US":"X"},"hosts":{},"chars":{"a":"Hyper+KeyA"}})").error().id,
            "script.layout.bad_stroke");
  EXPECT_EQ(Layout::parse(R"({"id":"x","name":{"en-US":"X"},"hosts":{},"chars":{"ab":"KeyA"}})").error().id,
            "script.layout.bad_char");
  EXPECT_EQ(Layout::parse(R"({"id":"x","name":{"en-US":"X"},"hosts":{},"chars":{"a":"KeyA"},"missing":["a"]})").error().id,
            "script.layout.bad_missing");
}

TEST(ScriptLayout, DeadKeys) {
  auto r = Layout::parse(R"({"id":"t","name":{"en-US":"T"},"hosts":{},
    "chars":{"a":"KeyA","ã":["Shift+Backquote","KeyA"],"~":["Shift+Backquote","Space"]}})");
  ASSERT_TRUE(r.ok());
  const auto& l = r.value();
  ASSERT_EQ(l.find(U'ã')->size(), 2u);
  EXPECT_TRUE(l.startsSequence(Stroke{kShift, 0x35}));
  auto s = parse("TYPE aã~\n");
  auto p = compile(s, l);
  ASSERT_TRUE(p.ok());
  EXPECT_EQ(p.steps.size(), 10u);  // a, (dead, a), (dead, space): 5 keys
  SimulatorOutput sim(l);
  Player pl(p, sim);
  pl.start(0);
  for (std::uint64_t t = 0; !pl.ended(); t += 10) pl.tick(t);
  EXPECT_EQ(sim.received(), "aã~");
}

TEST(ScriptLayout, StrokeNames) {
  Stroke s;
  ASSERT_TRUE(parseStroke("Shift+AltGr+KeyE", s));
  EXPECT_EQ(s, (Stroke{kShift | kAltGr, 0x08}));
  EXPECT_EQ(strokeName(s), "Shift+AltGr+KeyE");
  EXPECT_FALSE(parseStroke("Shift+Shift+KeyE", s));
  EXPECT_FALSE(parseStroke("", s));
  EXPECT_FALSE(parseStroke("Shift+", s));
}

TEST(ScriptLayout, LoadsDirectory) {
  std::vector<faina::Message> errors;
  auto all = loadLayouts(std::string(FAINA_SOURCE_DIR) + "/data/layouts", &errors);
  EXPECT_TRUE(errors.empty());
  ASSERT_GE(all.size(), 2u);
  EXPECT_EQ(all[0].id(), "en-US");
  EXPECT_EQ(all[1].name("it"), "Italiano");
}

// ---- engine -------------------------------------------------------------------------

TEST(ScriptEngine, SameScriptDifferentLayouts) {
  // On an Italian host the US keys for "@" and "/" type something else: the layout is
  // part of the script.
  auto s = parse("TYPE a@b/c\n");
  auto us = compile(s, layout("en-US"));
  ASSERT_TRUE(us.ok());
  SimulatorOutput onItalian(layout("it-IT"));
  Player pl(us, onItalian);
  pl.start(0);
  for (std::uint64_t t = 0; !pl.ended(); t += 5) pl.tick(t);
  EXPECT_EQ(onItalian.received(), "a\"b-c");
  EXPECT_EQ(simulate("TYPE a@b/c\n", "it-IT"), "a@b/c");
  EXPECT_EQ(simulate("TYPE a@b/c\n", "en-US"), "a@b/c");
}

TEST(ScriptEngine, MissingCharacterHasLineAndColumn) {
  auto p = compile(parse("TYPE ok\nTYPE a`b\n"), layout("it-IT"));
  EXPECT_FALSE(p.ok());
  ASSERT_EQ(p.diagnostics.size(), 1u);
  EXPECT_EQ(p.diagnostics[0].line, 2);
  EXPECT_EQ(p.diagnostics[0].column, 2);
  EXPECT_EQ(faina::paramValue(p.diagnostics[0].message.params, "char"), "`");
  EXPECT_TRUE(p.steps.empty());
}

TEST(ScriptEngine, ChordsAndText) {
  EXPECT_EQ(simulate("TYPE Ciao è\nPRESS CTRL+S\nTYPELN fine\n", "it-IT"), "Ciao è[Ctrl+S]fine\n");
  auto p = compile(parse("PRESS GUI SPACE\n"), layout("en-US"));
  ASSERT_EQ(p.steps.size(), 2u);
  EXPECT_EQ(p.steps[0].report, (Report{kGui, 0, 0x2C, 0, 0, 0, 0, 0}));
  EXPECT_EQ(p.steps[1].report, kReleaseAll);
  EXPECT_EQ(describeReport(p.steps[0].report), "GUI+SPACE");
}

TEST(ScriptEngine, EveryPressIsFollowedByARelease) {
  auto p = compile(parse("TYPE Hello World 123!\nPRESS ALT+F4\n"), layout("en-US"));
  ASSERT_TRUE(p.ok());
  for (std::size_t i = 0; i < p.steps.size(); ++i)
    if (p.steps[i].kind == Step::Kind::Press) {
      ASSERT_LT(i + 1, p.steps.size());
      EXPECT_EQ(p.steps[i + 1].kind, Step::Kind::Release);
    }
  EXPECT_EQ(p.durationMs, 2ULL * 20 * (16 + 1));
}

TEST(ScriptEngine, StopInEveryState) {
  auto p = compile(parse("TYPE ab\nWAIT 1000\nTYPE c\n"), layout("en-US"));
  ASSERT_TRUE(p.ok());
  // Ready, after a press (key down), during a wait, paused, and after the end.
  for (int when = 0; when < 5; ++when) {
    FakeOutput out;
    Player pl(p, out);
    std::uint64_t t = 0;
    if (when >= 1) {
      pl.start(t);
      pl.tick(t);  // first press
      if (when == 1) EXPECT_TRUE(pl.keyDown());
    }
    if (when == 2)
      while (pl.position() < 5) pl.tick(t += 1);  // inside WAIT 1000
    if (when == 3) pl.pause();
    if (when == 4)
      while (!pl.ended()) pl.tick(t += 10);
    std::size_t before = out.reports.size();
    pl.stop();
    if (when < 4) {
      EXPECT_EQ(pl.state(), PlayerState::Stopped) << when;
      ASSERT_GT(out.reports.size(), before) << when;
    }
    EXPECT_EQ(out.reports.empty() ? kReleaseAll : out.reports.back(), kReleaseAll) << when;
    EXPECT_TRUE(pl.lastReportReleasedAll()) << when;
    EXPECT_FALSE(pl.keyDown());
    std::size_t after = out.reports.size();
    pl.tick(t + 100000);  // nothing more after a stop
    EXPECT_EQ(out.reports.size(), after);
  }
}

TEST(ScriptEngine, PauseReleasesAndStepWorks) {
  auto p = compile(parse("TYPE abc\n"), layout("en-US"));
  FakeOutput out;
  Player pl(p, out);
  pl.start(0);
  pl.tick(0);  // a down
  ASSERT_TRUE(pl.keyDown());
  pl.pause();
  EXPECT_FALSE(pl.keyDown());
  EXPECT_EQ(out.reports.back(), kReleaseAll);
  EXPECT_EQ(pl.state(), PlayerState::Paused);
  pl.step(100);  // b down and up
  EXPECT_EQ(pl.state(), PlayerState::Paused);
  EXPECT_EQ(out.reports.back(), kReleaseAll);
  EXPECT_EQ(out.reports[out.reports.size() - 2][2], 0x05);
  pl.resume(200);
  for (std::uint64_t t = 200; !pl.ended(); t += 10) pl.tick(t);
  EXPECT_EQ(pl.state(), PlayerState::Finished);
  EXPECT_EQ(out.reports.back(), kReleaseAll);
}

TEST(ScriptEngine, OutputErrorAndDisconnectFollowTheStopPath) {
  auto p = compile(parse("TYPE abcdef\n"), layout("en-US"));
  {
    FakeOutput out;
    out.failAt = 3;
    Player pl(p, out);
    pl.start(0);
    for (std::uint64_t t = 0; !pl.ended(); t += 10) pl.tick(t);
    EXPECT_EQ(pl.state(), PlayerState::Failed);
    EXPECT_EQ(pl.reason(), StopReason::OutputError);
    EXPECT_EQ(out.reports.back(), kReleaseAll);  // the release was attempted
  }
  {
    FakeOutput out;
    Player pl(p, out);
    pl.start(0);
    pl.tick(0);
    out.link = false;
    pl.tick(100);
    EXPECT_EQ(pl.state(), PlayerState::Failed);
    EXPECT_EQ(pl.reason(), StopReason::Disconnected);
    EXPECT_EQ(out.reports.back(), kReleaseAll);
  }
}

// ---- gate (#23) ---------------------------------------------------------------------

TEST(ScriptGate, NothingReachesTheOutputWithoutAConfirmationForThatRun) {
  std::string src = "TYPE hello\n";
  auto s = parse(src);
  auto p = compile(s, layout("en-US"));
  RunSummary sum{"hello.txt", hashScript(src), s.stats.lines, p.durationMs, "en-US", false};

  FakeOutput usb;
  RunGate gate(usb);
  {
    // No permit: the player runs, the gate refuses every press; only releases pass.
    Player pl(p, gate);
    pl.start(0);
    for (std::uint64_t t = 0; !pl.ended(); t += 10) pl.tick(t);
    EXPECT_EQ(pl.state(), PlayerState::Failed);
    EXPECT_GT(gate.refused(), 0u);
    for (const auto& r : usb.reports) EXPECT_EQ(r, kReleaseAll);
  }
  // A permit for another script, or with other settings, does not open the gate.
  RunSummary other = sum;
  other.layout = "it-IT";
  EXPECT_FALSE(gate.open(gate.confirm(other), sum));
  other = sum;
  other.scriptHash ^= 1;
  EXPECT_FALSE(gate.open(gate.confirm(other), sum));

  // The right permit opens exactly one run.
  RunPermit permit = gate.confirm(sum);
  ASSERT_TRUE(gate.open(std::move(permit), sum));
  {
    usb.reports.clear();
    Player pl(p, gate);
    pl.start(0);
    for (std::uint64_t t = 0; !pl.ended(); t += 10) pl.tick(t);
    EXPECT_EQ(pl.state(), PlayerState::Finished);
    EXPECT_EQ(usb.reports.size(), p.steps.size());
  }
  gate.finish();
  EXPECT_EQ(usb.reports.back(), kReleaseAll);
  EXPECT_FALSE(gate.isOpen());
  // A second run needs a new permit; the used one cannot be replayed.
  usb.reports.clear();
  EXPECT_FALSE(gate.send(Report{0, 0, 0x04, 0, 0, 0, 0, 0}));
  EXPECT_TRUE(usb.reports.empty());
  RunPermit again = gate.confirm(sum);
  RunPermit moved = std::move(again);
  ASSERT_TRUE(gate.open(std::move(moved), sum));
  gate.finish();
  EXPECT_FALSE(gate.open(std::move(again), sum));  // moved-from: same serial, already used
}
