// SPDX-License-Identifier: GPL-3.0-or-later
// App logic without the UI: saving, corrupted files, scan session (cancel, lost
// network, closing mid-scan), the full PC path scan -> finding -> lesson -> quiz,
// diagnostics and challenges. Network tests only use loopback fakes.
#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <thread>

#include "fake_server.hpp"
#include "faina/app/challenges.hpp"
#include "faina/app/diagnostics.hpp"
#include "faina/app/lesson.hpp"
#include "faina/app/memory.hpp"
#include "faina/app/pace.hpp"
#include "faina/app/progress.hpp"
#include "faina/app/quiz.hpp"
#include "faina/app/scan_session.hpp"
#include "faina/app/settings.hpp"
#include "faina/app/storage.hpp"
#include "faina/findings.hpp"
#include "faina/toolbox.hpp"

namespace fs = std::filesystem;
using namespace faina;
using namespace faina::app;
using test::FakeTcpServer;

namespace {
const std::string kRoot = FAINA_SOURCE_DIR;
const Ipv4 kLoop{0x7F000001u};
Platform& P() { return posixPlatform(); }

struct TempDir {
  std::string path;
  TempDir() {
    path = (fs::temp_directory_path() / ("faina-app-" + std::to_string(::getpid()) + "-" +
                                         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
               .string();
    fs::create_directories(path);
  }
  ~TempDir() { fs::remove_all(path); }
  std::string file(const std::string& n) const { return path + "/" + n; }
};

void writeRaw(const std::string& p, const std::string& s) {
  std::ofstream(p, std::ios::binary) << s;
}

bool waitUntil(const std::function<bool()>& f, int ms) {
  auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
  while (std::chrono::steady_clock::now() < end) {
    if (f()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return f();
}
}  // namespace

// ---- storage, settings, progress ---------------------------------------------------------

TEST(AppStorage, AtomicWriteReplacesAndLeavesNoSiblings) {
  TempDir d;
  std::string p = d.file("sub/dir/x.json");
  ASSERT_TRUE(writeFileAtomic(p, "one"));
  ASSERT_TRUE(writeFileAtomic(p, "two"));
  EXPECT_EQ(*readFile(p), "two");
  EXPECT_FALSE(fs::exists(p + ".tmp"));
  EXPECT_FALSE(fs::exists(p + ".bak"));
}

TEST(AppSettings, RoundTripAndStrictParsing) {
  Settings s;
  s.acceptedNotice = kNoticeVersion;
  s.locale = "it";
  s.pace = "gentle";
  auto back = settingsFromJson(settingsToJson(s));
  ASSERT_TRUE(back);
  EXPECT_TRUE(back->accepted());
  EXPECT_EQ(back->locale, "it");
  EXPECT_EQ(back->pace, "gentle");
  EXPECT_FALSE(settingsFromJson("{\"schema\":1,\"pace\":\"warp\"}"));
  EXPECT_FALSE(settingsFromJson("{\"schema\":1,\"locale\":7}"));
  EXPECT_FALSE(settingsFromJson("{\"schema\":2}"));
  EXPECT_FALSE(settingsFromJson("{\"schema\":1,\"locale\":\"../../x\"}"));
  EXPECT_FALSE(settingsFromJson("not json"));
}

TEST(AppSettings, CorruptedFileFallsBackToBackupThenTempThenDefaults) {
  TempDir d;
  Settings s;
  s.acceptedNotice = kNoticeVersion;
  s.pace = "fast";
  ASSERT_TRUE(saveSettings(d.path, s));
  std::string p = d.file("settings.json");

  // Power lost after step 2 of a save: main renamed to .bak, .tmp half written.
  fs::rename(p, p + ".bak");
  writeRaw(p + ".tmp", "{\"schema\":1,\"pa");
  auto l = loadSettings(d.path);
  EXPECT_EQ(l.from, Recovered::Backup);
  EXPECT_EQ(l.settings.pace, "fast");

  // Only a complete .tmp left (power lost before the final rename).
  fs::remove(p + ".bak");
  writeRaw(p + ".tmp", settingsToJson(s));
  l = loadSettings(d.path);
  EXPECT_EQ(l.from, Recovered::Temp);
  EXPECT_TRUE(l.settings.accepted());

  // Garbage everywhere: defaults, notice shown again.
  writeRaw(p, std::string("\x00\xff garbage", 10));
  writeRaw(p + ".tmp", "{");
  l = loadSettings(d.path);
  EXPECT_EQ(l.from, Recovered::None);
  EXPECT_FALSE(l.settings.accepted());
  EXPECT_EQ(l.settings.pace, "normal");

  // The next save repairs everything.
  ASSERT_TRUE(saveSettings(d.path, s));
  EXPECT_EQ(loadSettings(d.path).from, Recovered::Main);
}

TEST(AppProgress, RoundTripCorruptionAndXp) {
  TempDir d;
  Progress p;
  p.lessonsRead = {"jwt", "subnets"};
  EXPECT_TRUE(p.recordQuiz("jwt", 2));
  EXPECT_FALSE(p.recordQuiz("jwt", 1));
  p.challengesSolved.insert("postcard");
  EXPECT_EQ(p.xp(), 2 * 10 + 2 * 20 + 50);
  EXPECT_EQ(p.level(), 2);
  ASSERT_TRUE(saveProgress(d.path, p));
  auto l = loadProgress(d.path);
  EXPECT_EQ(l.from, Recovered::Main);
  EXPECT_EQ(l.progress.quizBest.at("jwt"), 2);

  writeRaw(d.file("progress.json"), "{\"schema\":1,\"quiz_best\":{\"jwt\":\"lots\"}}");
  EXPECT_EQ(loadProgress(d.path).from, Recovered::None);
  EXPECT_FALSE(progressFromJson("{\"schema\":1,\"lessons_read\":[\"../etc\"]}"));
  EXPECT_FALSE(progressFromJson("{\"schema\":1,\"quiz_best\":{\"jwt\":1000}}"));
}

TEST(AppSettings, DeleteAppDataRemovesEverythingFainaWrote) {
  TempDir d;
  ASSERT_TRUE(saveSettings(d.path, Settings{}));
  ASSERT_TRUE(saveProgress(d.path, Progress{}));
  ASSERT_TRUE(writeFileAtomic(d.file("reports/scan-1.json"), "{}"));
  ASSERT_TRUE(appendLineSynced(d.file("diagnostics/log.txt"), "x"));
  ASSERT_TRUE(writeFileAtomic(d.file("cases/0123456789abcdef.json"), "{}"));
  ASSERT_TRUE(writeFileAtomic(d.file("exports/case-0123456789abcdef.html"), "<p>"));
  ASSERT_TRUE(writeFileAtomic(d.file("guest-test.json"), "{}"));
  writeRaw(d.file("settings.json.bak"), "{}");
  EXPECT_TRUE(deleteAppData(d.path));
  EXPECT_TRUE(fs::is_empty(d.path));
}

TEST(AppPace, LimitedSessionsCapConcurrency) {
  auto fast = paceOptions(Pace::Fast, false);
  auto applet = paceOptions(Pace::Fast, true);
  EXPECT_EQ(fast.ports.maxInFlight, 16);
  EXPECT_LE(applet.ports.maxInFlight, 4);
  EXPECT_LE(applet.discovery.maxInFlight, 8);
  EXPECT_LE(applet.identify.maxInFlight, 2);
  EXPECT_EQ(paceFromId("gentle"), Pace::Gentle);
  EXPECT_FALSE(paceFromId("ludicrous"));
}

// ---- lessons, quizzes, challenges ---------------------------------------------------------

TEST(AppContent, LessonOrderMatchesTheLessons) {
  std::set<std::string> files;
  for (const auto& e : fs::directory_iterator(kRoot + "/content/lessons/en-US")) files.insert(e.path().stem().string());
  std::set<std::string> order(lessonOrder().begin(), lessonOrder().end());
  EXPECT_EQ(files, order);
  for (const auto& f : findingCatalog()) EXPECT_TRUE(order.count(f.lesson)) << f.id;
}

TEST(AppContent, EveryLessonParsesAndHasAQuizInEveryLanguage) {
  for (const std::string loc : {"en-US", "it"}) {
    for (const auto& id : lessonOrder()) {
      Lesson l = loadLesson(kRoot + "/content/lessons", loc, id);
      EXPECT_EQ(l.locale, loc) << id;
      EXPECT_FALSE(l.title.empty()) << id;
      EXPECT_GE(l.blocks.size(), 3u) << id;
      for (const auto& b : l.blocks) EXPECT_EQ(b.text.find("**"), std::string::npos) << id;
      auto q = loadQuiz(kRoot + "/content/quizzes", loc, id);
      ASSERT_TRUE(q) << loc << " " << id;
      EXPECT_EQ(q.value().locale, loc);
      EXPECT_GE(q.value().questions.size(), 3u);
    }
  }
}

TEST(AppContent, LessonMarkdownSubset) {
  Lesson l = parseLesson("x", "# Title **bold**\n\nSome `code` and **strong**\ntext.\n\n- item *one*\n\n> *Note:* \"quote\"\n");
  EXPECT_EQ(l.title, "Title bold");
  ASSERT_EQ(l.blocks.size(), 3u);
  EXPECT_EQ(l.blocks[0].kind, LessonBlock::Kind::Paragraph);
  EXPECT_EQ(l.blocks[0].text, "Some code and strong text.");
  EXPECT_EQ(l.blocks[1].kind, LessonBlock::Kind::Bullet);
  EXPECT_EQ(l.blocks[1].text, "item one");
  EXPECT_EQ(l.blocks[2].kind, LessonBlock::Kind::Quote);
  EXPECT_EQ(loadLesson(kRoot + "/content/lessons", "de", "jwt").locale, "en-US");  // fallback
}

// #67: tables, numbered lists, code blocks and sub-headings are kept as such.
TEST(AppContent, LessonTablesListsAndCode) {
  Lesson l = parseLesson("x",
                         "# T\n\nIntro.\n\n| Prefix | Netmask | Addresses |\n|---|:---:|---|\n| /24 | `255.255.255.0` | 256 |\n"
                         "| /16 | 255.255.0.0 | 65536 |\n\n1. **First** step\n2. Second\n\n## Sub *head*\n\n```\n"
                         "faina-cli scan 10.0.0.1   # **not** stripped\n\n  indented\n```\nAfter.\n");
  ASSERT_EQ(l.blocks.size(), 7u);
  EXPECT_EQ(l.blocks[0].kind, LessonBlock::Kind::Paragraph);
  const LessonBlock& t = l.blocks[1];
  ASSERT_EQ(t.kind, LessonBlock::Kind::Table);
  ASSERT_EQ(t.rows.size(), 3u);  // header + 2, separator dropped
  EXPECT_EQ(t.rows[0], (std::vector<std::string>{"Prefix", "Netmask", "Addresses"}));
  EXPECT_EQ(t.rows[1], (std::vector<std::string>{"/24", "255.255.255.0", "256"}));
  EXPECT_EQ(l.blocks[2].kind, LessonBlock::Kind::Numbered);
  EXPECT_EQ(l.blocks[2].number, "1.");
  EXPECT_EQ(l.blocks[2].text, "First step");
  EXPECT_EQ(l.blocks[3].number, "2.");
  EXPECT_EQ(l.blocks[4].kind, LessonBlock::Kind::Heading);
  EXPECT_EQ(l.blocks[4].level, 2);
  EXPECT_EQ(l.blocks[4].text, "Sub head");
  EXPECT_EQ(l.blocks[5].kind, LessonBlock::Kind::Code);
  EXPECT_EQ(l.blocks[5].text, "faina-cli scan 10.0.0.1   # **not** stripped\n\n  indented");
  EXPECT_EQ(l.blocks[6].text, "After.");
  // An unclosed fence keeps the rest as code; "3.14 is pi" is not a list item.
  Lesson u = parseLesson("x", "# T\n\n3.14 is pi\n\n```\nx\n");
  ASSERT_EQ(u.blocks.size(), 2u);
  EXPECT_EQ(u.blocks[0].kind, LessonBlock::Kind::Paragraph);
  EXPECT_EQ(u.blocks[1].kind, LessonBlock::Kind::Code);
}

// Every lesson that has a table, a numbered list or code keeps it after parsing.
TEST(AppContent, EveryLessonKeepsItsStructure) {
  for (const std::string loc : {"en-US", "it"})
    for (const auto& id : lessonOrder()) {
      std::string md = *readFile(kRoot + "/content/lessons/" + loc + "/" + id + ".md", 1 << 20);
      Lesson l = parseLesson(id, md);
      auto count = [&](LessonBlock::Kind k) {
        return std::count_if(l.blocks.begin(), l.blocks.end(), [k](const LessonBlock& b) { return b.kind == k; });
      };
      if (md.find("\n|---") != std::string::npos) {
        EXPECT_GE(count(LessonBlock::Kind::Table), 1) << loc << "/" << id;
      }
      if (md.find("\n```") != std::string::npos) {
        EXPECT_GE(count(LessonBlock::Kind::Code), 1) << loc << "/" << id;
      }
      if (md.find("\n1. ") != std::string::npos) {
        EXPECT_GE(count(LessonBlock::Kind::Numbered), 2) << loc << "/" << id;
      }
      for (const auto& b : l.blocks) {
        EXPECT_EQ(b.text.find('|') != std::string::npos && b.kind != LessonBlock::Kind::Code, false) << loc << "/" << id << ": " << b.text;
        if (b.kind == LessonBlock::Kind::Table)
          for (const auto& r : b.rows) EXPECT_EQ(r.size(), b.rows[0].size()) << loc << "/" << id;
      }
    }
}

TEST(AppContent, QuizValidationAndRun) {
  EXPECT_FALSE(parseQuiz("x", "{\"questions\":[{\"id\":\"a\",\"question\":\"q\",\"choices\":[\"1\"],\"answer\":0,"
                              "\"explain\":\"e\",\"source\":\"s\"}]}"));
  EXPECT_FALSE(parseQuiz("x", "{\"questions\":[{\"id\":\"a\",\"question\":\"q\",\"choices\":[\"1\",\"2\"],\"answer\":2,"
                              "\"explain\":\"e\",\"source\":\"s\"}]}"));
  auto q = loadQuiz(kRoot + "/content/quizzes", "en-US", "jwt");
  ASSERT_TRUE(q);
  QuizRun run(q.value());
  int expected = 0;
  for (std::size_t i = 0; i < run.quiz().questions.size(); ++i) {
    int pick = i == 0 ? run.quiz().questions[i].answer : (run.quiz().questions[i].answer + 1) % 2;
    if (pick == run.quiz().questions[i].answer) ++expected;
    run.answer(pick);
    EXPECT_FALSE(run.answer(run.quiz().questions[i].answer));  // only the first answer counts
    run.next();
  }
  EXPECT_TRUE(run.finished());
  EXPECT_EQ(run.correct(), expected);
}

TEST(AppContent, EveryChallengeIsSolvableWithTheToolbox) {
  auto cs = loadChallenges(kRoot + "/content/challenges");
  ASSERT_TRUE(cs);
  ASSERT_EQ(cs.value().size(), 5u);
  std::map<std::string, std::string> solved;
  for (const auto& c : cs.value()) {
    if (c.tool == "base64") solved[c.id] = toolbox::base64Decode(c.inputs[0]).value();
    if (c.tool == "url") solved[c.id] = toolbox::urlDecode(toolbox::urlDecode(c.inputs[0]).value()).value();
    if (c.tool == "jwt") {
      auto j = toolbox::decodeJwt(c.inputs[0]);
      ASSERT_TRUE(j);
      auto payload = nlohmann::json::parse(j.value().payloadJson);
      solved[c.id] = payload["flag"].get<std::string>();
    }
    if (c.tool == "hash") {
      for (std::size_t i = 0; i < 3; ++i)
        if (toolbox::hash("sha256", c.inputs[i]).value() == c.inputs[3]) solved[c.id] = std::string(1, static_cast<char>('a' + i));
    }
    if (c.tool == "subnet") solved[c.id] = subnetInfo(c.inputs[0]).value().broadcast.str();
    ASSERT_TRUE(solved.count(c.id)) << c.id;
    EXPECT_TRUE(checkAnswer(c, solved[c.id])) << c.id;
    EXPECT_TRUE(checkAnswer(c, "  " + solved[c.id] + "\n")) << c.id;
    EXPECT_FALSE(checkAnswer(c, "FAINA{guess}")) << c.id;
  }
}

// ---- scan session -------------------------------------------------------------------------

namespace {
ScanConfig loopConfig(std::vector<std::uint16_t> ports) {
  ScanConfig c;
  c.network = *Cidr::parse("127.0.0.1/32");
  c.ports = std::move(ports);
  c.pace = paceOptions(Pace::Normal, false);
  c.signaturesDir = kRoot + "/data/signatures";
  c.useIcmp = false;  // not every CI runner allows ICMP sockets
  c.useMdns = c.useSsdp = false;
  c.networkCheckIntervalMs = 50;
  return c;
}
}  // namespace

TEST(AppScan, FullPathScanFindingLessonQuiz) {
  FakeTcpServer telnet([](int fd) { FakeTcpServer::sendAll(fd, std::string("\xff\xfd\x18\xff\xfd\x20", 6)); });
  FakeTcpServer http([](int fd) {
    FakeTcpServer::readSome(fd, 5000, 4);  // HTTP servers never speak first
    FakeTcpServer::sendAll(fd, "HTTP/1.1 200 OK\r\nServer: nginx/1.18.0\r\nContent-Length: 0\r\n\r\n");
  });
  ScanSession s(P(), [] { return true; });
  ASSERT_TRUE(s.start(loopConfig({telnet.port(), http.port()})));
  ASSERT_TRUE(waitUntil([&] { return !s.running(); }, 30000));
  auto snap = s.snapshot();
  EXPECT_EQ(snap.state, ScanState::Done);
  ASSERT_EQ(snap.hosts.size(), 1u);
  const HostResult& h = snap.hosts[0];
  EXPECT_EQ(h.openPorts.size(), 2u);
  ASSERT_FALSE(h.findings.empty());
  EXPECT_EQ(h.findings.front().id, "telnet_open");  // most severe first
  EXPECT_EQ(h.worst(), Severity::High);
  bool sawHttp = false;
  for (const auto& f : h.findings) sawHttp |= f.id == "http_server_version";
  EXPECT_TRUE(sawHttp);

  // Study mode: reliability, lesson and quiz for the finding.
  const Finding& f = h.findings.front();
  EXPECT_EQ(findingReliability(f, h).level, Confidence::High);
  EXPECT_EQ(std::string(severityTone(f.severity)), "risk");
  Lesson lesson = loadLesson(kRoot + "/content/lessons", "it", f.lesson);
  EXPECT_FALSE(lesson.title.empty());
  auto quiz = loadQuiz(kRoot + "/content/quizzes", "it", f.lesson);
  ASSERT_TRUE(quiz);
  QuizRun run(quiz.value());
  EXPECT_TRUE(run.answer(run.quiz().questions[0].answer));

  // Export
  auto rep = s.report();
  EXPECT_EQ(rep.findings.size(), h.findings.size());
  EXPECT_FALSE(rep.cancelled);
}

TEST(AppScan, UserCancelStopsQuickly) {
  ScanSession s(P(), [] { return true; });
  std::vector<std::uint16_t> many;
  for (std::uint16_t p = 20000; p < 22000; ++p) many.push_back(p);
  auto c = loopConfig(many);
  c.pace = paceOptions(Pace::Gentle, false);  // 25 ms between connections: ~50 s if not stopped
  ASSERT_TRUE(s.start(c));
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  auto t0 = std::chrono::steady_clock::now();
  s.stop(ScanSession::StopReason::User);
  ASSERT_TRUE(waitUntil([&] { return !s.running(); }, 3000));
  EXPECT_LT(std::chrono::steady_clock::now() - t0, std::chrono::seconds(2));
  EXPECT_EQ(s.snapshot().state, ScanState::Stopped);
  EXPECT_TRUE(s.report().cancelled);
}

TEST(AppScan, NetworkLossStopsTheScan) {
  std::atomic<int> calls{0};
  ScanSession s(P(), [&] { return ++calls < 3; });  // the network disappears after two checks
  std::vector<std::uint16_t> many;
  for (std::uint16_t p = 20000; p < 22000; ++p) many.push_back(p);
  auto c = loopConfig(many);
  c.pace = paceOptions(Pace::Gentle, false);
  ASSERT_TRUE(s.start(c));
  ASSERT_TRUE(waitUntil([&] { return !s.running(); }, 5000));
  EXPECT_EQ(s.snapshot().state, ScanState::NetworkLost);
}

TEST(AppScan, NoNetworkAtStart) {
  ScanSession s(P(), [] { return false; });
  ASSERT_TRUE(s.start(loopConfig({1})));
  ASSERT_TRUE(waitUntil([&] { return !s.running(); }, 3000));
  EXPECT_EQ(s.snapshot().state, ScanState::NetworkLost);
  EXPECT_TRUE(s.snapshot().hosts.empty());
}

TEST(AppScan, SuspendInterruptsAndClosingMidScanDoesNotHang) {
  std::vector<std::uint16_t> many;
  for (std::uint16_t p = 20000; p < 22000; ++p) many.push_back(p);
  auto c = loopConfig(many);
  c.pace = paceOptions(Pace::Gentle, false);
  {
    ScanSession s(P(), [] { return true; });
    ASSERT_TRUE(s.start(c));
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    s.stop(ScanSession::StopReason::Suspended);
    s.wait();
    EXPECT_EQ(s.snapshot().state, ScanState::Interrupted);
    ASSERT_FALSE(s.snapshot().notes.empty());
    EXPECT_EQ(s.snapshot().notes.back().id, "note.sleep_resume");
  }
  auto t0 = std::chrono::steady_clock::now();
  {
    ScanSession s(P(), [] { return true; });
    ASSERT_TRUE(s.start(c));
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }  // destructor: the app closes during a scan
  EXPECT_LT(std::chrono::steady_clock::now() - t0, std::chrono::seconds(3));
}

TEST(AppScan, SleepDetectorSeesClockJumps) {
  SleepDetector d(10000, 10000);
  d.reset(1000, 1700000000);
  EXPECT_FALSE(d.slept(1250, 1700000000));   // a normal look
  EXPECT_FALSE(d.slept(1500, 1700000001));   // wall clock seconds tick over
  EXPECT_FALSE(d.slept(1750, 1699990000));   // wall clock set back: not sleep
  EXPECT_FALSE(d.slept(2000, 1699990005));   // wall clock ahead by 5 s: under the threshold
  EXPECT_TRUE(d.slept(2250, 1699990060));    // monotonic stopped, wall clock went on a minute
  EXPECT_TRUE(d.slept(62250, 1699990120));   // monotonic went on a minute between two looks
  EXPECT_FALSE(d.slept(62500, 1699990120));
}

namespace {
// posixPlatform() whose clocks can be pushed forward, as after a sleep.
class JumpPlatform final : public Platform {
 public:
  const char* name() const override { return "test"; }
  IcmpSocket openIcmpSocket() override { return P().openIcmpSocket(); }
  std::vector<NetInterface> interfaces() override { return P().interfaces(); }
  std::int64_t wallClockUnix() override { return P().wallClockUnix() + wallAhead.load(); }
  std::uint64_t monotonicMs() override { return P().monotonicMs() + monoAhead.load(); }
  bool randomBytes(std::uint8_t* out, std::size_t len) override { return P().randomBytes(out, len); }
  std::atomic<std::int64_t> wallAhead{0};
  std::atomic<std::uint64_t> monoAhead{0};
};
}  // namespace

// #75: a clock jump during a scan stops it as Interrupted, without the resume message.
TEST(AppScan, ClockJumpInterruptsTheScan) {
  std::vector<std::uint16_t> many;
  for (std::uint16_t p = 20000; p < 22000; ++p) many.push_back(p);
  for (int which = 0; which < 2; ++which) {
    JumpPlatform jp;
    auto c = loopConfig(many);
    c.pace = paceOptions(Pace::Gentle, false);
    ScanSession s(jp, [] { return true; });
    ASSERT_TRUE(s.start(c));
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    ASSERT_TRUE(s.running());
    if (which == 0) jp.wallAhead = 120;       // monotonic clock stopped during sleep
    else jp.monoAhead = 120000;               // monotonic clock kept going
    ASSERT_TRUE(waitUntil([&] { return !s.running(); }, 3000)) << which;
    auto snap = s.snapshot();
    EXPECT_EQ(snap.state, ScanState::Interrupted) << which;
    ASSERT_FALSE(snap.notes.empty());
    EXPECT_EQ(snap.notes.back().id, "note.sleep_clock");
  }
}

TEST(AppScan, NoClockJumpNoInterruption) {
  JumpPlatform jp;
  ScanSession s(jp, [] { return true; });
  std::vector<std::uint16_t> some;
  for (std::uint16_t p = 20000; p < 20060; ++p) some.push_back(p);
  auto c = loopConfig(some);
  c.sleepCheckMs = 20;  // many looks during a short scan
  ASSERT_TRUE(s.start(c));
  ASSERT_TRUE(waitUntil([&] { return !s.running(); }, 20000));  // macOS refuses loopback connects slower
  EXPECT_EQ(s.snapshot().state, ScanState::Done);
}

TEST(AppScan, HostKindAndFindingAddress) {
  HostResult h;
  h.host.address = *Ipv4::parse("192.168.1.1");
  EXPECT_EQ(guessHostKind(h, Ipv4::parse("192.168.1.1")), "router");
  h.openPorts.push_back({h.host.address, 9100, TcpState::Open, 1});
  EXPECT_EQ(guessHostKind(h, std::nullopt), "printer");
  Finding f;
  f.target = "192.0.2.7:23";
  EXPECT_EQ(findingAddress(f)->str(), "192.0.2.7");
}

namespace {
// A host on a documentation address with the given mDNS service types and open ports.
HostResult kindHost(std::initializer_list<const char*> services, std::initializer_list<std::uint16_t> ports) {
  HostResult h;
  h.host.address = *Ipv4::parse("192.0.2.20");
  for (const char* s : services) h.host.services.insert(std::string(s) + "._tcp.local");
  for (auto p : ports) h.openPorts.push_back({h.host.address, p, TcpState::Open, 1});
  return h;
}
std::string kindOf(std::initializer_list<const char*> services, std::initializer_list<std::uint16_t> ports = {}) {
  return guessHostKind(kindHost(services, ports), Ipv4::parse("192.0.2.1"));
}
}  // namespace

// #76: AirPlay and RTSP alone do not win over file sharing or remote login.
TEST(AppScan, HostKindMediaSignalsDoNotHideComputersAndNas) {
  EXPECT_EQ(kindOf({"_airplay", "_raop"}), "tv");
  EXPECT_EQ(kindOf({"_googlecast"}), "tv");
  EXPECT_EQ(kindOf({"_airplay", "_raop", "_smb"}, {22}), "pc");  // a Mac with file sharing and SSH
  EXPECT_EQ(kindOf({"_airplay"}, {3389}), "pc");
  EXPECT_EQ(kindOf({"_airplay"}, {5900}), "pc");
  EXPECT_EQ(kindOf({"_airplay", "_raop"}, {445, 5000}), "pc");  // 5000 is the Mac AirPlay receiver
  EXPECT_EQ(kindOf({"_smb"}, {445, 5000, 554}), "nas");         // a NAS with RTSP
  EXPECT_EQ(kindOf({}, {445, 5000, 554}), "nas");               // same, with mDNS not answered in time
  EXPECT_EQ(kindOf({"_afpovertcp", "_rtsp"}), "nas");
  EXPECT_EQ(kindOf({}, {554}), "camera");
  EXPECT_EQ(kindOf({"_rtsp"}), "camera");
  EXPECT_EQ(kindOf({"_companion-link"}), "phone");
  EXPECT_EQ(kindOf({"_hap"}), "iot");
  EXPECT_EQ(kindOf({}, {22}), "pc");
  EXPECT_EQ(kindOf({}, {445}), "pc");
  EXPECT_EQ(kindOf({}), "unknown");
}

// #76 reopened: a MacBook that receives AirPlay announces model=MacBookAir10,1 but no
// file sharing or remote login. The Apple model decides, before every other signal.
TEST(AppScan, HostKindFromTheAppleModel) {
  auto withModel = [](const char* model, std::initializer_list<const char*> services, std::initializer_list<std::uint16_t> ports = {}) {
    HostResult h = kindHost(services, ports);
    h.host.model = model;
    return guessHostKind(h, Ipv4::parse("192.0.2.1"));
  };
  EXPECT_EQ(withModel("MacBookAir10,1", {"_airplay", "_raop"}), "pc");
  EXPECT_EQ(withModel("MacBookPro18,3", {"_airplay"}, {5000, 7000}), "pc");
  EXPECT_EQ(withModel("iMac21,1", {"_airplay", "_raop"}), "pc");
  EXPECT_EQ(withModel("Macmini9,1", {"_airplay"}), "pc");
  EXPECT_EQ(withModel("Mac14,3", {"_airplay"}), "pc");               // Mac Studio and newer Macs
  EXPECT_EQ(withModel("MacBookAir10,1", {"_airplay", "_ipp"}), "pc"); // sharing a printer
  EXPECT_EQ(withModel("AppleTV6,2", {"_airplay", "_raop"}), "tv");
  EXPECT_EQ(withModel("AppleTV14,1", {"_airplay"}, {22}), "tv");      // not a computer because of a port
  EXPECT_EQ(withModel("AudioAccessory5,1", {"_airplay", "_raop"}), "tv");
  EXPECT_EQ(withModel("SomeVendorTV", {"_airplay"}), "tv");           // not Apple: the usual rules
  EXPECT_EQ(withModel("", {"_airplay", "_raop"}), "tv");
  // The gateway is still the router.
  HostResult r = kindHost({"_airplay"}, {});
  r.host.address = *Ipv4::parse("192.0.2.1");
  r.host.model = "MacBookAir10,1";
  EXPECT_EQ(guessHostKind(r, Ipv4::parse("192.0.2.1")), "router");
  EXPECT_EQ(kindFromModel("macbook"), "");  // the prefixes are case-sensitive, as Apple writes them
}

// ---- diagnostics --------------------------------------------------------------------------

TEST(AppDiagnostics, TcpTellsOpenClosedApart) {
  TempDir d;
  DiagLog log(d.file("diagnostics/log.txt"), &P());
  FakeTcpServer open([](int) {});
  TcpProbePlan plan;
  plan.target = kLoop;
  plan.openCandidates = {open.port()};
  plan.closedCandidates = {test::closedPort(), test::closedPort()};
  plan.silentAddress.reset();
  plan.timeoutMs = 500;
  DiagResult r = diagTcp(P(), plan, log, nullptr);
  EXPECT_EQ(r.status, DiagStatus::Passed);
  ASSERT_EQ(r.lines.size(), 4u);  // three probes + one getpeername check for the open port
  EXPECT_EQ(paramValue(r.lines[0].params, "state"), "open");
  EXPECT_EQ(paramValue(r.lines[1].params, "state"), "closed");
  EXPECT_EQ(paramValue(r.lines[1].params, "so_error"), std::to_string(ECONNREFUSED));
  EXPECT_EQ(r.lines[3].id, "diag.line.tcp_peer");
  EXPECT_EQ(paramValue(r.lines[3].params, "kind"), "open");
  EXPECT_EQ(paramValue(r.lines[3].params, "peer"), "ok");
  // The log has every step, flushed, and no address.
  auto text = readFile(log.path());
  ASSERT_TRUE(text);
  EXPECT_NE(text->find("tcp: connect to"), std::string::npos);
  EXPECT_EQ(text->find("127.0.0.1"), std::string::npos);
}

TEST(AppDiagnostics, ClosedPortsThatLookOpenFail) {
  TempDir d;
  DiagLog log(d.file("log.txt"));
  FakeTcpServer a([](int) {}), b([](int) {});
  TcpProbePlan plan;
  plan.target = kLoop;
  plan.openCandidates = {a.port()};
  plan.closedCandidates = {a.port(), b.port()};  // what a broken SO_ERROR would look like
  plan.silentAddress.reset();
  EXPECT_EQ(diagTcp(P(), plan, log, nullptr).status, DiagStatus::Failed);
}

namespace {
TcpOutcome outcome(TcpState s, int e = 0) {
  TcpOutcome o;
  o.state = s;
  o.sysError = e;
  return o;
}
bool hasLine(const DiagResult& r, const std::string& id) {
  for (const auto& l : r.lines)
    if (l.id == id) return true;
  return false;
}
}  // namespace

// The case #12 is about: SO_ERROR is 0 after a refusal, so ports 1 and 9 "connect",
// while the silent address times out as it should. Must be "failed", not "inconclusive".
TEST(AppDiagnostics, ClosedLookOpenWhileSilentTimesOutFails) {
  TcpProbePlan plan;  // defaults: 8 open candidates, ports 1 and 9, 192.0.2.1:80
  std::vector<TcpOutcome> out(plan.openCandidates.size(), outcome(TcpState::Timeout));
  out[0] = outcome(TcpState::Open);
  out.push_back(outcome(TcpState::Open));                   // port 1
  out.push_back(outcome(TcpState::Open));                   // port 9
  out.push_back(outcome(TcpState::Timeout, ETIMEDOUT));     // 192.0.2.1
  DiagResult r;
  decideTcp(plan, out, r);
  EXPECT_EQ(r.status, DiagStatus::Failed);
  EXPECT_TRUE(hasLine(r, "diag.line.tcp_all_open"));
}

TEST(AppDiagnostics, OneClosedLooksOpenIsInconclusive) {
  TcpProbePlan plan;
  std::vector<TcpOutcome> out(plan.openCandidates.size(), outcome(TcpState::Timeout));
  out[0] = outcome(TcpState::Open);
  out.push_back(outcome(TcpState::Open));
  out.push_back(outcome(TcpState::Refused, ECONNREFUSED));
  out.push_back(outcome(TcpState::Timeout, ETIMEDOUT));
  DiagResult r;
  decideTcp(plan, out, r);
  EXPECT_EQ(r.status, DiagStatus::Inconclusive);
  EXPECT_TRUE(hasLine(r, "diag.line.tcp_some_closed_open"));
}

TEST(AppDiagnostics, PassNeedsARefusal) {
  TcpProbePlan plan;
  std::vector<TcpOutcome> out(plan.openCandidates.size(), outcome(TcpState::Timeout));
  out[0] = outcome(TcpState::Open);
  out.push_back(outcome(TcpState::Timeout, ETIMEDOUT));  // router drops instead of refusing
  out.push_back(outcome(TcpState::Timeout, ETIMEDOUT));
  out.push_back(outcome(TcpState::Timeout, ETIMEDOUT));
  DiagResult r;
  decideTcp(plan, out, r);
  EXPECT_EQ(r.status, DiagStatus::Inconclusive);
  EXPECT_TRUE(hasLine(r, "diag.line.tcp_no_refused"));
}

#ifdef __linux__
// The same case end to end, with real sockets. The "silent" endpoint is a listener
// whose accept queue is full: Linux drops further SYNs, so connecting times out.
TEST(AppDiagnostics, ClosedLookOpenWhileSilentTimesOutFailsEndToEnd) {
  TempDir d;
  DiagLog log(d.file("log.txt"));
  FakeTcpServer a([](int) {}), b([](int) {});
  int silent = ::socket(AF_INET, SOCK_STREAM, 0);
  ASSERT_GE(silent, 0);
  sockaddr_in sa{};
  sa.sin_family = AF_INET;
  sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  ASSERT_EQ(::bind(silent, reinterpret_cast<sockaddr*>(&sa), sizeof sa), 0);
  ASSERT_EQ(::listen(silent, 0), 0);
  socklen_t len = sizeof sa;
  ASSERT_EQ(::getsockname(silent, reinterpret_cast<sockaddr*>(&sa), &len), 0);
  int filler = ::socket(AF_INET, SOCK_STREAM, 0);
  ASSERT_EQ(::connect(filler, reinterpret_cast<sockaddr*>(&sa), sizeof sa), 0);  // fills the queue

  TcpProbePlan plan;
  plan.target = kLoop;
  plan.openCandidates = {a.port()};
  plan.closedCandidates = {a.port(), b.port()};  // "closed" ports that connect
  plan.silentAddress = kLoop;
  plan.silentPort = ntohs(sa.sin_port);
  plan.timeoutMs = 500;
  DiagResult r = diagTcp(P(), plan, log, nullptr);
  ::close(filler);
  ::close(silent);
  EXPECT_EQ(r.status, DiagStatus::Failed);
  EXPECT_TRUE(hasLine(r, "diag.line.tcp_all_open"));
  ASSERT_EQ(r.lines.size(), 4u + 3u + 1u);  // 4 probes, 3 getpeername checks, the verdict
  EXPECT_EQ(paramValue(r.lines[3].params, "state"), "filtered");
  EXPECT_EQ(r.lines[4].id, "diag.line.tcp_peer");
}
#endif

TEST(AppDiagnostics, MulticastWithoutAnswersIsNotAnError) {
  TempDir d;
  DiagLog log(d.file("log.txt"));
  MulticastPlan plan;
  plan.mdns = {kLoop, test::closedPort()};
  plan.ssdp = {kLoop, test::closedPort()};
  plan.listenMs = 200;
  DiagResult r = diagMulticast(P(), plan, log, nullptr);
  EXPECT_EQ(r.status, DiagStatus::Passed);
  EXPECT_EQ(r.lines.back().id, "diag.line.multicast_silent");
}

namespace {
// posixPlatform() with a chosen wall clock.
class ClockPlatform final : public Platform {
 public:
  explicit ClockPlatform(std::int64_t now) : now_(now) {}
  const char* name() const override { return "test"; }
  IcmpSocket openIcmpSocket() override { return P().openIcmpSocket(); }
  std::vector<NetInterface> interfaces() override { return P().interfaces(); }
  std::int64_t wallClockUnix() override { return now_; }
  std::uint64_t monotonicMs() override { return P().monotonicMs(); }
  bool randomBytes(std::uint8_t* out, std::size_t len) override { return P().randomBytes(out, len); }

 private:
  std::int64_t now_;
};

// A loopback port with nothing listening (connect is refused at once).
std::uint16_t closedLoopbackPort() {
  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  ::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a);
  socklen_t len = sizeof a;
  ::getsockname(fd, reinterpret_cast<sockaddr*>(&a), &len);
  ::close(fd);
  return ntohs(a.sin_port);
}
}  // namespace

// #70: with a wrong console clock the test says why it is inconclusive and what to do,
// also when the handshake itself fails.
TEST(AppDiagnostics, TlsWrongClockSaysToFixDateAndTime) {
  TempDir d;
  DiagLog log(d.file("log.txt"));
  std::uint16_t port = closedLoopbackPort();
  ClockPlatform wrong(0);  // 1970: before the build date
  DiagResult r = diagTls(wrong, kLoop, port, "", log);
  EXPECT_TRUE(hasLine(r, "diag.line.clock_bad"));
  EXPECT_TRUE(hasLine(r, "diag.line.clock_fix"));
  EXPECT_EQ(r.status, DiagStatus::Failed);  // nothing listens there

  DiagResult ok = diagTls(P(), kLoop, port, "", log);
  EXPECT_TRUE(hasLine(ok, "diag.line.clock_ok"));
  EXPECT_FALSE(hasLine(ok, "diag.line.clock_fix"));
}

// #63: numbers from the diagnostics report of the console test (Switch Lite, started from
// a game): the process looks full because libnx/hbloader give nearly all of it to the
// heap at start-up. The decision must come from the heap.
TEST(AppMemory, ConsoleNumbersFromTheReport) {
  constexpr std::uint64_t MiB = 1ull << 20;
  MemoryInfo m;
  m.known = true;
  m.total = 3189 * MiB;
  m.used = 3185 * MiB;
  ASSERT_LT(m.total - m.used, kScanMinFreeHeap);  // the old check refused every scan

  EXPECT_EQ(scanMemoryVerdict(m), MemoryVerdict::Unknown);  // process numbers alone never refuse

  m.heap.known = true;
  m.heap.size = 3176 * MiB;  // total minus code and the 2 MiB libnx leaves aside
  m.heap.allocated = 60 * MiB;
  EXPECT_EQ(m.heap.free(), 3116 * MiB);
  EXPECT_EQ(scanMemoryVerdict(m), MemoryVerdict::Enough);
}

TEST(AppMemory, HeapThreshold) {
  constexpr std::uint64_t MiB = 1ull << 20;
  MemoryInfo m;
  m.heap.known = true;
  m.heap.size = 400 * MiB;  // an applet-sized heap
  m.heap.allocated = 400 * MiB - 24 * MiB;
  EXPECT_EQ(scanMemoryVerdict(m), MemoryVerdict::Enough);
  m.heap.allocated += 1;
  EXPECT_EQ(scanMemoryVerdict(m), MemoryVerdict::Low);
  m.heap.allocated = 500 * MiB;  // inconsistent numbers: nothing free, not a wrap-around
  EXPECT_EQ(m.heap.free(), 0u);
  EXPECT_EQ(scanMemoryVerdict(m), MemoryVerdict::Low);
  m.heap.size = 0;
  EXPECT_EQ(scanMemoryVerdict(m), MemoryVerdict::Unknown);
}

TEST(AppDiagnostics, NetworkComparison) {
  TempDir d;
  DiagLog log(d.file("log.txt"));
  NetView v;
  v.ok = true;
  v.address = *Ipv4::parse("192.168.1.23");
  v.netmask = *Ipv4::parse("255.255.255.0");
  v.gateway = *Ipv4::parse("192.168.1.1");
  EXPECT_EQ(diagNetwork(v, Cidr::parse("192.168.1.0/24"), "application", 12, log).status, DiagStatus::Passed);
  EXPECT_EQ(diagNetwork(v, Cidr::parse("10.0.0.0/24"), "application", 12, log).status, DiagStatus::Inconclusive);
  v.ok = false;
  EXPECT_EQ(diagNetwork(v, std::nullopt, "applet", 2, log).status, DiagStatus::Failed);
}

TEST(AppDiagnostics, RedactionAndReportHaveNoAddresses) {
  EXPECT_EQ(redact("gw 192.168.1.1 mac aa:bb:cc:dd:ee:ff ok"), "gw <ip> mac <mac> ok");
  EXPECT_EQ(redact("AA-BB-CC-DD-EE-FF"), "<mac>");
  EXPECT_EQ(redact("version 1.9.0 and 20.0.1"), "version 1.9.0 and 20.0.1");
  EXPECT_EQ(redact("10.0.0.255:443"), "<ip>:443");
  DiagResult r;
  r.status = DiagStatus::Passed;
  r.lines.push_back({"diag.line.nifm", {{"address", "192.168.1.23"}, {"prefix", "24"}, {"gateway", "192.168.1.1"}}});
  DiagReportMeta m;
  m.firmware = "20.0.1";
  m.createdAt = 1766400000;
  TempDir d;
  std::string path = saveDiagnosticsReport(d.path, m, {{"network", r}});
  ASSERT_FALSE(path.empty());
  EXPECT_NE(path.find("/diagnostics/report-"), std::string::npos);
  auto text = readFile(path);
  ASSERT_TRUE(text);
  EXPECT_EQ(text->find("192.168"), std::string::npos);
  EXPECT_NE(text->find("20.0.1"), std::string::npos);
  EXPECT_NE(text->find("\"passed\""), std::string::npos);
}
