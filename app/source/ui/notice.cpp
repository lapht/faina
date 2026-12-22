// SPDX-License-Identifier: GPL-3.0-or-later
// First run: own or authorised networks only, accepted by holding A (or touching and
// holding the bar) for 1.2 seconds.
#include "ui/app_state.hpp"
#include "ui/screens.hpp"
#include "ui/widgets.hpp"

namespace faina::ui {

namespace {

constexpr long long kHoldUs = 1'200'000;

class HoldBar : public ProgressBar {
 public:
  explicit HoldBar(std::function<void()> done) : done_(std::move(done)) { setHeight(16); }
  void press() {
    long long now = static_cast<long long>(brls::getCPUTimeUsec());
    if (now - last_ > 700'000) start_ = now;  // a new press (repeats come every 100 ms after ~0.5 s)
    last_ = now;
  }
  void draw(NVGcontext* vg, float x, float y, float w, float h, brls::Style s, brls::FrameContext* c) override {
    long long now = static_cast<long long>(brls::getCPUTimeUsec());
    bool held = touching_ || now - last_ < 700'000;
    if (touching_) last_ = now;
    float p = held ? static_cast<float>(now - start_) / static_cast<float>(kHoldUs) : 0.f;
    setProgress(p);
    ProgressBar::draw(vg, x, y, w, h, s, c);
    if (held && p >= 1.f && !fired_) {
      fired_ = true;
      brls::sync(done_);
    }
  }
  void touch(bool down) {
    if (down && !touching_) start_ = static_cast<long long>(brls::getCPUTimeUsec());
    touching_ = down;
  }

 private:
  std::function<void()> done_;
  long long start_ = 0, last_ = -10'000'000;
  bool touching_ = false, fired_ = false;
};

class NoticeScreen : public Screen {
 public:
  NoticeScreen() : Screen("", "") { hasHeader_ = false; }

 protected:
  void build() override {
    hints_->setVisibility(brls::Visibility::GONE);
    auto* scene = new Sprite(pictureAtlas(ctx().res + "brand/scenes/rooftops-empty.png"), "all", 1);
    scene->setPositionType(brls::PositionType::ABSOLUTE);
    scene->setPositionTop(0);
    scene->setPositionLeft(0);
    body_->addView(scene);

    auto* panel = new brls::Box(brls::Axis::COLUMN);
    panel->setPositionType(brls::PositionType::ABSOLUTE);
    panel->setPositionTop(56);
    panel->setPositionLeft(460);
    panel->setWidth(770);
    panel->setBackgroundColor(col::surface());
    panel->setPadding(36, 40, 32, 40);
    auto* title = new Text(tr("app.notice.title"), size::title, col::cream(), Face::ExtraBold);
    title->setMarginBottom(16);
    panel->addView(title);
    for (const char* k : {"app.notice.body", "app.notice.own"}) {
      auto* t = new Text(tr(k), size::body, col::cream());
      t->setMarginBottom(12);
      panel->addView(t);
    }
    auto* privacy = new Text(tr("app.notice.privacy"), size::small + 2, col::muted());
    privacy->setMarginBottom(24);
    panel->addView(privacy);

    auto* holdRow = new brls::Box(brls::Axis::ROW);
    holdRow->setAlignItems(brls::AlignItems::CENTER);
    holdRow->setFocusable(true);
    holdRow->setHideHighlight(true);
    holdRow->addView(new KeyCap("A"));
    auto* col2 = new brls::Box(brls::Axis::COLUMN);
    col2->setGrow(1);
    col2->setMarginLeft(18);
    col2->addView(new Text(tr("app.nav.hold_accept"), size::body, col::cream(), Face::SemiBold));
    bar_ = new HoldBar([] {
      ctx().settings.acceptedNotice = app::kNoticeVersion;
      persistSettings();
      // The notice sits on RootActivity, so it can be popped; the home screen replaces it
      // and B on home has nowhere to go back to.
      brls::Application::popActivity(brls::TransitionAnimation::FADE, [] { pushHome(); });
    });
    bar_->setMarginTop(8);
    col2->addView(bar_);
    holdRow->addView(col2);
    holdRow->registerAction("", brls::BUTTON_A, [this](brls::View*) {
      bar_->press();
      return true;
    }, true, true);
    holdRow->addGestureRecognizer(new brls::TapGestureRecognizer([this](brls::TapGestureStatus s, brls::Sound*) {
      bar_->touch(s.state == brls::GestureState::UNSURE || s.state == brls::GestureState::START);
    }));
    panel->addView(holdRow);
    auto* hint = new Text(tr("app.notice.hold_hint"), size::small, col::muted());
    hint->setMarginTop(10);
    panel->addView(hint);
    body_->addView(panel);

    auto* mascot = new Sprite(mascotAtlas(), "idle", 4);
    mascot->setPositionType(brls::PositionType::ABSOLUTE);
    mascot->setPositionTop(720 - 256 - 80);
    mascot->setPositionLeft(140);
    body_->addView(mascot);
    auto* b = bubble(tr("mascot.notice"), 420);
    b->setPositionType(brls::PositionType::ABSOLUTE);
    b->setPositionTop(530);
    b->setPositionLeft(420);
    body_->addView(b);

    root_->registerAction("", brls::BUTTON_B, [](brls::View*) {
      brls::Application::quit();
      return true;
    }, true);
    root_->registerAction("", brls::BUTTON_START, [](brls::View*) {
      brls::Application::quit();
      return true;
    }, true);
  }

 private:
  HoldBar* bar_ = nullptr;
};

}  // namespace

namespace {
class RootActivity : public brls::Activity {
 public:
  brls::View* createContentView() override {
    auto* b = new brls::Box(brls::Axis::COLUMN);
    b->setDimensions(1280, 720);
    b->setBackgroundColor(col::night());
    return b;
  }
};
}  // namespace

void pushRoot() { brls::Application::pushActivity(new RootActivity(), brls::TransitionAnimation::NONE); }

void pushNotice() { brls::Application::pushActivity(new NoticeScreen()); }

}  // namespace faina::ui
