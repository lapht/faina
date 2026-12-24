// SPDX-License-Identifier: GPL-3.0-or-later
// PC only: a scripted tour that opens every screen and saves a screenshot of each,
// used to review the interface in English and Italian (tools/app_shots.py).
// FAINA_SHOTS=<dir> enables it; images are written as <dir>/<nn>-<name>.ppm.
#ifndef __SWITCH__
#include <borealis/extern/glad/glad.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "faina/app/lesson.hpp"
#include "faina/app/guest_test.hpp"
#include "faina/app/script_studio.hpp"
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

// ---- FAINA_UI_CHECK: back, modals and rebuilds on the screens that rebuild lists ----------
// Regression check for #92: returning to a screen, or closing a modal over it, must
// leave the focus on a live, attached view of the top activity. Run under ASan
// (preset app-asan): a dangling focus is a heap-use-after-free there.

int g_uiFailures = 0;

// borealis keeps a scroller's content out of its children.
struct ScrollerContent : brls::ScrollingFrame {
  static brls::View* of(brls::ScrollingFrame* s) {
    brls::View* brls::ScrollingFrame::*content = &ScrollerContent::contentView;
    return s->*content;
  }
};

void press(brls::ControllerButton b) { brls::Application::onControllerButtonPressed(b, false); }

brls::Activity* topActivity() {
  auto stack = brls::Application::getActivitiesStack();
  return stack.empty() ? nullptr : stack.back();
}

bool topIsModal() { return topActivity() && !dynamic_cast<Screen*>(topActivity()); }

void collectRows(brls::View* v, std::vector<Row*>& out) {
  if (auto* r = dynamic_cast<Row*>(v)) {
    out.push_back(r);
    return;
  }
  if (auto* sf = dynamic_cast<brls::ScrollingFrame*>(v)) {
    if (auto* c = ScrollerContent::of(sf)) collectRows(c, out);
    return;
  }
  if (auto* b = dynamic_cast<brls::Box*>(v))
    for (auto* c : b->getChildren()) collectRows(c, out);
}

std::vector<Row*> topRows() {
  std::vector<Row*> out;
  if (auto* a = topActivity()) collectRows(a->getContentView(), out);
  return out;
}

void focusNth(std::size_t n) {
  auto rows = topRows();
  if (rows.empty()) return;
  brls::Application::giveFocus(rows[std::min(n, rows.size() - 1)]);
}

// The focus is on a view of the top activity, reachable from its content view.
enum class Top { Screen, Modal };

// The focus is on a live view of the top activity, reachable from its content view;
// the top activity is a modal or the screen titled `title` ("" for home).
void checkFocus(const std::string& where, Top expected, const std::string& title) {
  brls::View* f = brls::Application::getCurrentFocus();
  std::string why;
  brls::Activity* top = topActivity();
  auto* screen = dynamic_cast<Screen*>(top);
  if (topIsModal() != (expected == Top::Modal)) why = expected == Top::Modal ? "expected a modal on top" : "expected a screen on top";
  else if (screen && screen->screenTitle() != title) why = "on the wrong screen: '" + screen->screenTitle() + "'";
  else if (!f) why = "no focus";
  else if (f->getParentActivity() != top) why = "focus outside the top activity";
  else {
    brls::View* v = f;
    for (; v->getParent(); v = v->getParent()) {
      brls::View* p = v->getParent();
      if (auto* sf = dynamic_cast<brls::ScrollingFrame*>(p)) {
        if (ScrollerContent::of(sf) != v) why = "focus detached from a scroller";
      } else if (auto* b = dynamic_cast<brls::Box*>(p)) {
        auto& ch = b->getChildren();
        if (std::find(ch.begin(), ch.end(), v) == ch.end()) why = "focus on a detached view";
      }
      if (!why.empty()) break;
    }
    if (why.empty() && v != top->getContentView()) why = "focus not under the content view";
  }
  if (why.empty()) {
    std::printf("UI CHECK ok %s\n", where.c_str());
  } else {
    ++g_uiFailures;
    std::printf("UI CHECK FAIL %s: %s\n", where.c_str(), why.c_str());
  }
  std::fflush(stdout);
}

Step act(const std::string& what, std::function<void()> fn, int waitMs = 700) {
  return {"", [what, fn] {
            std::printf("UI STEP %s\n", what.c_str());
            std::fflush(stdout);
            fn();
          }, waitMs, nullptr};
}
// `titleKey`: the i18n id of the screen expected on top ("" for home, ignored for a modal).
Step check(const std::string& where, const std::string& titleKey, Top expected = Top::Screen) {
  return {"", [where, titleKey, expected] { checkFocus(where, expected, titleKey.empty() ? "" : tr(titleKey)); }, 100, nullptr};
}
Step checkModal(const std::string& where) { return check(where, "", Top::Modal); }

using B = brls::ControllerButton;

// Close `count` modals with B, checking the focus after each; `titleKey` is the screen below.
void closeModals(std::vector<Step>& s, const std::string& where, int count, const std::string& titleKey) {
  for (int i = 1; i <= count; ++i) {
    s.push_back(act(where + ": close modal " + std::to_string(i), [] { press(B::BUTTON_B); }, 500));
    s.push_back(check(where + ": after closing modal " + std::to_string(i), titleKey, i < count ? Top::Modal : Top::Screen));
  }
}

std::uint16_t localHttpPort() {
  // app_shots.py lists the HTTP server last in FAINA_SCAN_PORTS.
  const char* p = std::getenv("FAINA_SCAN_PORTS");
  std::string s = p ? p : "";
  auto comma = s.rfind(',');
  return static_cast<std::uint16_t>(std::atoi(s.substr(comma == std::string::npos ? 0 : comma + 1).c_str()));
}

void writeCheckLedger() {
  writeTourLedger();
  app::LoadedLedger l = app::loadLedger(ctx().dataDir);
  // A plain HTTP server on 127.0.0.1: the TLS check fails after the probe's timeout.
  l.ledger.follow(*Ipv4::parse("127.0.0.1"), localHttpPort(), "");
  app::saveLedger(ctx().dataDir, l.ledger);
}

void caseSteps(std::vector<Step>& s) {
  const std::string list = "case.list_title";
  s.push_back({"", [] {
                 std::string after = exportJson(ctx().scan->report());
                 g_caseId = addReportToCase("", after, "Check");
                 addReportToCase(g_caseId, after, "");
               }, 300, nullptr});
  s.push_back(act("cases", [] { pushCases(); }, 900));
  s.push_back(check("cases: opened", list));
  // Rows: "new case", then the case. Back from a case: bug 1 of the alpha.1 console test.
  s.push_back(act("cases: open the case", [] {
    focusNth(1);
    press(B::BUTTON_A);
  }, 900));
  s.push_back({"", [] { checkFocus("case: opened", Top::Screen, "Check"); }, 100, nullptr});  // titled after the case
  s.push_back(act("case: back", [] { press(B::BUTTON_B); }, 900));
  s.push_back(check("cases: back from a case", list));
  s.push_back(act("cases: down/up", [] {
    press(B::BUTTON_NAV_DOWN);
    press(B::BUTTON_NAV_UP);
  }, 300));
  s.push_back(check("cases: after moving", list));
  s.push_back(act("cases: open the case again", [] {
    focusNth(1);
    press(B::BUTTON_A);
  }, 900));
  // Case rows: report 1, report 2, "compare the last two", findings..., notes, case actions.
  s.push_back(act("case: report menu", [] {
    focusNth(0);
    press(B::BUTTON_A);
  }, 500));
  s.push_back(checkModal("case: report menu"));
  s.push_back(act("case: cancel the menu", [] { press(B::BUTTON_B); }, 500));
  s.push_back(act("case: compare the last two", [] {
    focusNth(2);
    press(B::BUTTON_A);
  }, 900));
  s.push_back(check("compare: opened", "case.compare.title"));
  s.push_back(act("compare: back", [] { press(B::BUTTON_B); }, 900));
  s.push_back(act("case: finding status", [] {
    focusNth(3);
    press(B::BUTTON_A);
  }, 500));
  s.push_back(checkModal("case: status menu"));
  s.push_back(act("case: choose a status", [] {
    press(B::BUTTON_NAV_DOWN);
    press(B::BUTTON_A);
  }, 700));
  s.push_back(act("case: back to the list", [] { press(B::BUTTON_B); }, 900));
  s.push_back(check("cases: back again", list));
  // Delete all, then the message on top: bug 2.
  s.push_back(act("cases: delete all", [] { press(B::BUTTON_X); }, 500));
  s.push_back(checkModal("cases: delete-all confirmation"));
  s.push_back(act("cases: confirm", [] { press(B::BUTTON_A); }, 700));
  s.push_back(checkModal("cases: deleted message"));
  s.push_back(act("cases: close the message", [] { press(B::BUTTON_A); }, 700));
  s.push_back(check("cases: after deleting all", list));
  s.push_back(act("cases: down/up", [] {
    press(B::BUTTON_NAV_DOWN);
    press(B::BUTTON_NAV_UP);
  }, 300));
  s.push_back(check("cases: after moving", list));
  s.push_back(act("cases: back home", [] { press(B::BUTTON_B); }, 900));
  s.push_back(check("scan: back from cases", "app.scan.title"));
}

void trustSteps(std::vector<Step>& s) {
  const std::string t = "trust.title";
  // Rows: check all, from scan, add by address, then the followed services:
  // nas (3), router with a pending identity (4), 127.0.0.1 (5).
  s.push_back(act("trust", [] {
    writeCheckLedger();
    pushTrust();
  }, 900));
  s.push_back(check("trust: opened", t));
  s.push_back(act("trust: follow from scan", [] {
    focusNth(1);
    press(B::BUTTON_A);
  }, 500));
  s.push_back(checkModal("trust: from scan (no TLS in this scan)"));
  closeModals(s, "trust: from scan", 1, t);
  s.push_back(act("trust: menu of the changed service", [] {
    focusNth(4);
    press(B::BUTTON_A);
  }, 500));
  s.push_back(checkModal("trust: service menu"));
  s.push_back(act("trust: accept the new identity", [] { press(B::BUTTON_A); }, 700));
  s.push_back(check("trust: accepted", t));
  s.push_back(act("trust: menu of the first service", [] {
    focusNth(3);
    press(B::BUTTON_A);
  }, 500));
  s.push_back(act("trust: unfollow", [] {
    press(B::BUTTON_NAV_DOWN);
    press(B::BUTTON_NAV_DOWN);
    press(B::BUTTON_A);
  }, 700));
  s.push_back(check("trust: unfollowed", t));
  // 127.0.0.1 is now row 4: check it, then open a menu while the check runs. The check
  // ends under that modal (rebuild under a modal) and adds its own message on top.
  s.push_back(act("trust: menu of the local service", [] {
    focusNth(4);
    press(B::BUTTON_A);
  }, 500));
  s.push_back(act("trust: check it", [] { press(B::BUTTON_A); }, 400));
  s.push_back(act("trust: a menu while the check runs", [] {
    focusNth(4);
    press(B::BUTTON_A);
  }, 400));
  s.push_back(checkModal("trust: busy message"));
  s.push_back({"", nullptr, 1500, [] { return !job("trust").running(); }});
  s.push_back(checkModal("trust: check ended under a modal"));
  closeModals(s, "trust: after the check", 2, t);
  s.push_back(act("trust: down/up", [] {
    press(B::BUTTON_NAV_DOWN);
    press(B::BUTTON_NAV_UP);
  }, 300));
  s.push_back(check("trust: after moving", t));
  s.push_back(act("trust: back", [] { press(B::BUTTON_B); }, 900));
  s.push_back(check("scan: back from trust", "app.scan.title"));
}

void guestSteps(std::vector<Step>& s) {
  const std::string g = "guest.title";
  // Choosing: references (the two router ones), from scan, add, save, lesson.
  s.push_back(act("guest", [] {
    app::deleteGuest(ctx().dataDir);
    pushGuest();
  }, 900));
  s.push_back(check("guest: opened", g));
  s.push_back(act("guest: from scan", [] {
    focusNth(topRows().size() - 4);
    press(B::BUTTON_A);
  }, 500));
  s.push_back(checkModal("guest: services of the scan"));
  s.push_back(act("guest: pick a service", [] { press(B::BUTTON_A); }, 700));
  s.push_back(check("guest: reference added", g));
  s.push_back({"", [] {
                 // The added reference must survive the modal (resumed() used to reload the file).
                 if (topRows().size() != 7) {
                   ++g_uiFailures;
                   std::printf("UI CHECK FAIL guest: %zu rows after adding a reference, expected 7\n", topRows().size());
                 } else {
                   std::printf("UI CHECK ok guest: the added reference is kept\n");
                 }
               }, 100, nullptr});
  s.push_back(act("guest: remove a reference", [] {
    focusNth(0);
    press(B::BUTTON_A);
  }, 500));
  s.push_back(check("guest: reference removed", g));
  s.push_back(act("guest: lesson", [] {
    focusNth(topRows().size() - 1);
    press(B::BUTTON_A);
  }, 900));
  s.push_back(act("lesson: back", [] { press(B::BUTTON_B); }, 900));
  s.push_back(check("guest: back from the lesson", g));
  s.push_back(act("guest: back", [] { press(B::BUTTON_B); }, 900));
  // A finished test: restart asks for confirmation, then rebuilds from its callback.
  s.push_back(act("guest: finished test", [] {
    writeTourGuest();
    pushGuest();
  }, 900));
  s.push_back(check("guest: result", g));
  s.push_back(act("guest: restart", [] {
    focusNth(topRows().size() - 1);
    press(B::BUTTON_A);
  }, 500));
  s.push_back(checkModal("guest: restart confirmation"));
  s.push_back(act("guest: confirm restart", [] { press(B::BUTTON_A); }, 700));
  s.push_back(check("guest: restarted", g));
  s.push_back(act("guest: back", [] { press(B::BUTTON_B); }, 900));
  s.push_back(check("scan: back from guest", "app.scan.title"));
}

void studioSteps(std::vector<Step>& s) {
  const std::string lib = "studio.title";
  // Library rows: the 3 examples, "no scripts yet", new, import, layout, lesson.
  s.push_back(act("studio", [] { pushStudio(); }, 900));
  s.push_back(check("studio: opened", lib));
  s.push_back(act("studio: open the first example", [] {
    focusNth(0);
    press(B::BUTTON_A);
  }, 900));
  // Script rows: simulate, run, layout, duplicate, then the lines.
  s.push_back(act("script: simulate", [] {
    focusNth(0);
    press(B::BUTTON_A);
  }, 900));
  s.push_back(check("simulate: opened", "studio.sim.title"));
  s.push_back(act("simulate: play, pause, step, to the end", [] {
    press(B::BUTTON_A);
    press(B::BUTTON_A);
    press(B::BUTTON_X);
    press(B::BUTTON_RB);
  }, 600));
  s.push_back(act("simulate: back", [] { press(B::BUTTON_B); }, 900));
  s.push_back(act("script: line menu", [] {
    focusNth(5);
    press(B::BUTTON_Y);
  }, 600));
  s.push_back(checkModal("script: menu"));
  s.push_back(act("script: close the menu", [] { press(B::BUTTON_B); }, 500));
  s.push_back({"", [] { checkFocus("script: after the menu", Top::Screen, app::builtInScripts(ctx().res)[0].titleIn(ctx().locale)); },
               100, nullptr});
  s.push_back(act("script: send over USB", [] {
    focusNth(1);
    press(B::BUTTON_A);
  }, 900));
  s.push_back(check("usb: opened", "studio.usb.title"));
  s.push_back(act("usb: connect (not available on PC)", [] { press(B::BUTTON_A); }, 700));
  s.push_back(act("usb: back", [] { press(B::BUTTON_B); }, 900));
  s.push_back(act("script: back", [] { press(B::BUTTON_B); }, 900));
  s.push_back(check("studio: back again", lib));
  s.push_back(act("studio: back home", [] { press(B::BUTTON_B); }, 900));
}

// FAINA_UI_CHECK=all|cases|trust|guest (comma-separated).
std::vector<Step> uiCheckSteps(const std::string& which) {
  auto wants = [&](const char* name) { return which == "1" || which == "all" || which.find(name) != std::string::npos; };
  std::vector<Step> s = {
      {"", [] {
         ctx().settings.acceptedNotice = app::kNoticeVersion;
         persistSettings();
         pop();
         pushHome();
       }, 800, nullptr},
      {"", [] { startScan(); }, 800, nullptr},
      {"", [] { activateFocus(); }, 1500, nullptr},
      {"", nullptr, 800, scanFinished},
  };
  if (wants("cases")) caseSteps(s);
  if (wants("trust")) trustSteps(s);
  if (wants("guest")) guestSteps(s);
  if (wants("studio")) studioSteps(s);
  s.push_back({"", [] {
                 std::printf(g_uiFailures ? "UI CHECK FAILED %d\n" : "UI CHECK PASSED\n", g_uiFailures);
                 std::fflush(stdout);
               }, 100, nullptr});
  return s;
}

}  // namespace

void startScreenshotTour() {
  if (const char* which = std::getenv("FAINA_UI_CHECK")) {
    g_steps = uiCheckSteps(which);
    g_timer = new brls::RepeatingTimer();
    g_timer->setCallback(tick);
    g_timer->start(50);
    return;
  }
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
      {"studio", [] { pushStudio(); }, 900, nullptr},
      {"studio-script", [] { activateFocus(); }, 900, nullptr},
      {"studio-simulate", [] { activateFocus(); }, 900, nullptr},
      {"studio-simulated", [] { brls::Application::onControllerButtonPressed(brls::BUTTON_RB, false); }, 900, nullptr},
      {"", [] { pop(); }, 400, nullptr},
      {"studio-usb", [] {
         focusNth(1);
         activateFocus();
       }, 900, nullptr},
      {"studio-usb-pc", [] { activateFocus(); }, 900, nullptr},
      {"", [] { pop(); pop(); pop(); }, 500, nullptr},
      {"lesson-usb", [] { pushLesson("usb-keyboards"); }, 1000, nullptr},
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
