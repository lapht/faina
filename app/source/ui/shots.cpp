// SPDX-License-Identifier: GPL-3.0-or-later
// PC only: a scripted tour that opens every screen and saves a screenshot of each,
// used to review the interface in English and Italian (tools/app_shots.py).
// FAINA_SHOTS=<dir> enables it; images are written as <dir>/<nn>-<name>.ppm.
#ifndef __SWITCH__
#include <borealis/extern/glad/glad.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "faina/app/lesson.hpp"
#include "faina/app/guest_test.hpp"
#include "faina/app/trust_ledger.hpp"
#include "faina/report.hpp"
#include "ui/app_state.hpp"
#include "ui/screens.hpp"
#include "ui/widgets.hpp"

namespace faina::ui {

namespace {

struct Step {
  std::string name;  // empty: no screenshot
  std::function<void()> action;
  int waitMs;                   // minimum wait after the action
  std::function<bool()> until;  // optional: keep waiting (up to 60 s) until true
};

std::vector<Step> g_steps;
std::size_t g_next = 0;
int g_shot = 0;
brls::RepeatingTimer* g_timer = nullptr;
long long g_due = 0;

long long nowMs() { return static_cast<long long>(brls::getCPUTimeUsec() / 1000); }

void capture(const std::string& name) {
  const char* dir = std::getenv("FAINA_SHOTS");
  int w = static_cast<int>(brls::Application::windowWidth), h = static_cast<int>(brls::Application::windowHeight);
  std::vector<unsigned char> px(static_cast<std::size_t>(w) * h * 3);
  glReadBuffer(GL_BACK);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
  char file[512];
  std::snprintf(file, sizeof file, "%s/%02d-%s.ppm", dir, ++g_shot, name.c_str());
  if (std::FILE* f = std::fopen(file, "wb")) {
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; --y) std::fwrite(px.data() + static_cast<std::size_t>(y) * w * 3, 1, static_cast<std::size_t>(w) * 3, f);
    std::fclose(f);
  }
  std::printf("SHOT %s\n", file);
  std::fflush(stdout);
}

void activateFocus() {
  if (auto* r = dynamic_cast<Row*>(brls::Application::getCurrentFocus())) r->activate();
}

void pop() { brls::Application::popActivity(brls::TransitionAnimation::NONE); }

void tick() {
  if (g_next > 0) {
    const Step& prev = g_steps[g_next - 1];
    if (nowMs() < g_due) return;
    if (prev.until && !prev.until() && nowMs() < g_due + 60000) return;
  }
  if (g_next > 0 && !g_steps[g_next - 1].name.empty()) capture(g_steps[g_next - 1].name);
  if (g_next >= g_steps.size()) {
    g_timer->stop();
    std::printf("TOUR DONE\n");
    std::fflush(stdout);
    brls::Application::quit();
    return;
  }
  Step& s = g_steps[g_next++];
  if (s.action) s.action();
  g_due = nowMs() + s.waitMs;
}

std::string g_caseId;

// A case with two reports of the tour's scan: the first without the last open port,
// so the comparison has something to show. Then the save menu of the scan screen.
void saveTourCase() {
  std::string after = exportJson(ctx().scan->report());
  auto j = nlohmann::ordered_json::parse(after, nullptr, false);
  if (j.contains("ports") && !j["ports"]["open"].empty()) j["ports"]["open"].erase(j["ports"]["open"].size() - 1);
  if (j.contains("services") && !j["services"].empty()) j["services"].erase(j["services"].size() - 1);
  g_caseId = addReportToCase("", j.dump(), "Home network");
  addReportToCase(g_caseId, after, "");
  chooseCaseFor(tr("app.scan.save_case"), [](const std::string&) {});
}

// Two followed services (documentation addresses): one known, one with a new issuer.
// A finished guest test (documentation addresses): one reference answered.
void writeTourGuest() {
  app::GuestExperiment e;
  e.main.address = *Ipv4::parse("192.0.2.30");
  e.main.netmask = *Ipv4::parse("255.255.255.0");
  e.main.gateway = *Ipv4::parse("192.0.2.1");
  e.references = {{*Ipv4::parse("192.0.2.1"), 80, "router_admin", ""}, {*Ipv4::parse("192.0.2.20"), 445, "scan_service", "smb"}};
  app::NetworkFingerprint g;
  g.address = *Ipv4::parse("198.51.100.12");
  g.netmask = e.main.netmask;
  g.gateway = *Ipv4::parse("198.51.100.1");
  e.guest = g;
  e.guestChange = app::NetworkChange::Different;
  e.fromGuest = {{0, app::RefOutcome::NotReachable, "timeout", 0}, {1, app::RefOutcome::Reachable, "open", 12}};
  e.phase = app::GuestPhase::Tested;
  app::saveGuest(ctx().dataDir, e);
}

void writeTourLedger() {
  auto id = [](char c, const std::string& issuer, const std::string& until, bool self) {
    app::TrustIdentity i;
    i.certSha256 = std::string(64, c);
    i.spkiSha256 = std::string(63, c) + "0";
    i.subject = "CN=router.home.arpa";
    i.issuer = issuer;
    i.notBefore = "2026-01-01T00:00:00Z";
    i.notAfter = until;
    i.selfIssued = self;
    i.firstSeen = i.lastSeen = "2026-12-01T10:00:00Z";
    return i;
  };
  app::TrustLedger l;
  app::TrustEntry* a = l.follow(*Ipv4::parse("192.0.2.10"), 443, "nas.home.arpa");
  a->known.push_back(id('a', "CN=Home CA", "2027-06-01T00:00:00Z", false));
  a->lastCheck = "2026-12-20T09:00:00Z";
  app::TrustEntry* b = l.follow(*Ipv4::parse("192.0.2.1"), 443, "router.home.arpa");
  b->known.push_back(id('b', "CN=Home CA", "2027-03-01T00:00:00Z", false));
  b->pending = id('c', "CN=router.home.arpa", "2036-01-01T00:00:00Z", true);
  b->change = app::IdentityChange::NowSelfSigned;
  b->state = app::TrustState::Changed;
  b->lastCheck = "2026-12-20T09:00:00Z";
  app::saveLedger(ctx().dataDir, l);
}

bool scanFinished() { return ctx().scan && !ctx().scan->running(); }

brls::ScrollingFrame* findScroller(brls::View* v) {
  if (auto* s = dynamic_cast<brls::ScrollingFrame*>(v)) return s;
  if (auto* b = dynamic_cast<brls::Box*>(v))
    for (auto* c : b->getChildren())
      if (auto* s = findScroller(c)) return s;
  return nullptr;
}

// Scrolls the top screen's first scrolling frame (borealis clamps to the end).
void scrollTo(float y) {
  auto stack = brls::Application::getActivitiesStack();
  if (stack.empty()) return;
  if (auto* s = findScroller(stack.back()->getContentView())) s->setContentOffsetY(y, false);
}

// FAINA_SHOTS_LESSONS: every lesson, top to bottom, for checking the layout (#67).
std::vector<Step> lessonSteps() {
  std::vector<Step> steps = {
      {"", [] {
         ctx().settings.acceptedNotice = app::kNoticeVersion;
         pop();
         pushHome();
       }, 600, nullptr}};
  for (const auto& id : app::lessonOrder()) {
    steps.push_back({"lesson-" + id + "-1", [id] { pushLesson(id); }, 900, nullptr});
    for (int page = 2; page <= 4; ++page)
      steps.push_back({"lesson-" + id + "-" + std::to_string(page), [page] { scrollTo(470.f * static_cast<float>(page - 1)); }, 500, nullptr});
    steps.push_back({"", [] { pop(); }, 400, nullptr});
  }
  return steps;
}

}  // namespace

void startScreenshotTour() {
  if (std::getenv("FAINA_SHOTS_LESSONS")) {
    g_steps = lessonSteps();
    g_timer = new brls::RepeatingTimer();
    g_timer->setCallback(tick);
    g_timer->start(50);
    return;
  }
  g_steps = {
      {"notice", nullptr, 1500, nullptr},
      {"", [] {
         ctx().settings.acceptedNotice = app::kNoticeVersion;
         persistSettings();
         pop();
         pushHome();
       }, 800, nullptr},
      {"home", nullptr, 600, nullptr},
      {"scan-confirm", [] { startScan(); }, 800, nullptr},
      {"scan-running", [] { activateFocus(); }, 1500, nullptr},
      {"", nullptr, 800, scanFinished},
      {"scan-done", nullptr, 1200, nullptr},
      {"host", [] { pushHost(0); }, 1000, nullptr},
      {"save-choice", [] { saveTourCase(); }, 600, nullptr},
      {"cases", [] { pushCases(); }, 900, nullptr},
      {"case", [] { openCase(g_caseId); }, 900, nullptr},
      {"case-compare", [] { pushCompareLatest(g_caseId); }, 900, nullptr},
      {"", [] { pop(); pop(); pop(); pop(); }, 500, nullptr},
      {"network", [] { pushNetwork(); }, 900, nullptr},
      {"upnp", [] { pushUpnp(); }, 700, nullptr},
      // Wait for the job, then for the screen's own timer to pick up the result.
      {"", [] { activateFocus(); }, 1500, [] { return !job("upnp").running(); }},
      {"upnp-listed", nullptr, 700, nullptr},
      {"", [] { pop(); }, 400, nullptr},
      {"privacy", [] { pushPrivacy(); }, 700, nullptr},
      {"", [] { activateFocus(); }, 1500, [] { return !job("privacy").running(); }},
      {"privacy-listed", nullptr, 700, nullptr},
      {"", [] { pop(); }, 400, nullptr},
      {"dns", [] {
         setDnsTourNames({"nas.home.arpa", "www.example.com"});
         if (const char* o = std::getenv("FAINA_DNS_OTHER")) setDnsTourOther(o);
         pushDns();
       }, 700, nullptr},
      {"", [] { startDnsTour(); }, 1500, [] { return !job("dns").running(); }},
      {"dns-results", nullptr, 700, nullptr},
      {"", [] { pop(); }, 400, nullptr},
      {"guest", [] { pushGuest(); }, 800, nullptr},
      {"", [] { pop(); writeTourGuest(); }, 400, nullptr},
      {"guest-result", [] { pushGuest(); }, 800, nullptr},
      {"", [] { pop(); }, 400, nullptr},
      {"trust", [] { writeTourLedger(); pushTrust(); }, 900, nullptr},
      {"", [] { pop(); }, 400, nullptr},
      {"trust-changed", [] { pushTrust(4); }, 900, nullptr},
      {"", [] { pop(); pop(); }, 500, nullptr},
      {"lesson", [] { pushLesson("cleartext-protocols"); }, 1000, nullptr},
      {"quiz", [] { pushQuiz("cleartext-protocols"); }, 900, nullptr},
      {"quiz-answered", [] { activateFocus(); }, 900, nullptr},
      {"", [] { pop(); pop(); pop(); pop(); }, 600, nullptr},
      {"academy", [] { pushAcademy(); }, 900, nullptr},
      {"", [] { pop(); }, 300, nullptr},
      {"challenges", [] { pushChallenges(); }, 900, nullptr},
      {"challenge", [] { pushChallenge("token"); }, 900, nullptr},
      {"tool-jwt", [] { pushTool("jwt", "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJzdWIiOiJndWVzdCIsInJvbGUiOiJ2aWV3ZXIifQ.c2ln"); }, 900, nullptr},
      {"", [] { pop(); pop(); pop(); }, 400, nullptr},
      {"toolbox", [] { pushToolbox(); }, 900, nullptr},
      {"tool-subnet", [] { pushTool("subnet", "192.168.10.77/26"); }, 900, nullptr},
      {"", [] { pop(); pop(); }, 400, nullptr},
      {"diagnostics", [] { pushDiagnostics(); }, 900, nullptr},
      {"diagnostics-network", [] { activateFocus(); }, 1500, [] { return !ctx().diagnosticRunning; }},
      {"", [] { pop(); }, 400, nullptr},
      {"settings", [] { pushSettings(); }, 900, nullptr},
      {"licenses", [] { pushLicenses(); }, 900, nullptr},
  };
  g_timer = new brls::RepeatingTimer();
  g_timer->setCallback(tick);
  g_timer->start(50);
}

}  // namespace faina::ui
#endif
