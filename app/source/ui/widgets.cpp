// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/widgets.hpp"

#include <borealis/extern/nanovg/stb_image.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <nlohmann/json.hpp>
#include <sstream>

#include "faina_colors.h"
#include "ui/app_state.hpp"

namespace faina::ui {

// ---- Text -------------------------------------------------------------------------------

Text::Text(const std::string& text, float size, NVGcolor color, Face face) {
  setFontSize(size);
  setTextColor(color);
  setFace(face);
  setText(text);
  setLineHeight(1.3f);
}

void Text::setFace(Face f) {
  font = fontId(f);
  invalidate();
}

// ---- atlases ------------------------------------------------------------------------------

namespace {

Atlas g_icons, g_mascot;
std::map<std::string, std::unique_ptr<Atlas>> g_pictures;

bool loadImage(Atlas& a, const std::string& png, bool makeTinted) {
  NVGcontext* vg = brls::Application::getNVGContext();
  int w = 0, h = 0, n = 0;
  unsigned char* px = stbi_load(png.c_str(), &w, &h, &n, 4);
  if (!px) {
    brls::Logger::error("faina: cannot load {}", png);
    return false;
  }
  a.width = w;
  a.height = h;
  a.image = nvgCreateImageRGBA(vg, w, h, NVG_IMAGE_NEAREST, px);
  if (makeTinted) {
    const std::uint32_t cream = faina::color::cream, night = faina::color::night;
    auto near = [](int a1, int b1) { return std::abs(a1 - b1) < 48; };
    for (int i = 0; i < w * h; ++i) {
      unsigned char* p = px + i * 4;
      if (p[3] > 0 && near(p[0], (cream >> 24) & 0xFF) && near(p[1], (cream >> 16) & 0xFF) && near(p[2], (cream >> 8) & 0xFF)) {
        p[0] = (night >> 24) & 0xFF;
        p[1] = (night >> 16) & 0xFF;
        p[2] = (night >> 8) & 0xFF;
      }
    }
    a.tinted = nvgCreateImageRGBA(vg, w, h, NVG_IMAGE_NEAREST, px);
  }
  stbi_image_free(px);
  return true;
}

void loadAtlas(Atlas& a, const std::string& dir, bool makeTinted) {
  std::ifstream in(dir + "atlas.json");
  std::stringstream ss;
  ss << in.rdbuf();
  auto j = nlohmann::json::parse(ss.str(), nullptr, false);
  if (j.is_discarded() || !j.contains("frames")) {
    brls::Logger::error("faina: bad atlas {}", dir);
    return;
  }
  for (auto it = j["frames"].begin(); it != j["frames"].end(); ++it)
    a.frames[it.key()] = {it.value().value("x", 0), it.value().value("y", 0), it.value().value("w", 0), it.value().value("h", 0)};
  loadImage(a, dir + "atlas.png", makeTinted);
}

}  // namespace

void loadAtlases(const std::string& res) {
  loadAtlas(g_icons, res + "brand/icons/", true);
  loadAtlas(g_mascot, res + "brand/mascot/", false);
}
Atlas& iconAtlas() { return g_icons; }
Atlas& mascotAtlas() { return g_mascot; }

Atlas& pictureAtlas(const std::string& path) {
  auto& slot = g_pictures[path];
  if (!slot) {
    slot = std::make_unique<Atlas>();
    if (loadImage(*slot, path, false)) slot->frames["all"] = {0, 0, slot->width, slot->height};
  }
  return *slot;
}

// ---- Sprite -------------------------------------------------------------------------------

Sprite::Sprite(Atlas& atlas, const std::string& frame, int scale) : atlas_(atlas), scale_(scale < 1 ? 1 : scale) {
  setFrame(frame);
  setFocusable(false);
}

void Sprite::setFrame(const std::string& frame) {
  frame_ = frame;
  auto it = atlas_.frames.find(frame);
  if (it != atlas_.frames.end()) setDimensions(static_cast<float>(it->second.w * scale_), static_cast<float>(it->second.h * scale_));
}

void Sprite::setAnimation(std::vector<std::string> frames, int msPerFrame) {
  anim_ = std::move(frames);
  msPerFrame_ = msPerFrame;
  if (!anim_.empty()) setFrame(anim_.front());
}

void Sprite::draw(NVGcontext* vg, float x, float y, float, float, brls::Style, brls::FrameContext*) {
  std::string f = frame_;
  if (!anim_.empty() && msPerFrame_ > 0) {
    auto ms = static_cast<long long>(brls::getCPUTimeUsec() / 1000);
    f = anim_[static_cast<std::size_t>((ms / msPerFrame_) % static_cast<long long>(anim_.size()))];
  }
  auto it = atlas_.frames.find(f);
  int img = tinted_ && atlas_.tinted >= 0 ? atlas_.tinted : atlas_.image;
  if (it == atlas_.frames.end() || img < 0) return;
  const auto& fr = it->second;
  float s = static_cast<float>(scale_);
  x = std::round(x);
  y = std::round(y);  // whole pixels: no blur
  NVGpaint paint = nvgImagePattern(vg, x - static_cast<float>(fr.x) * s, y - static_cast<float>(fr.y) * s,
                                   static_cast<float>(atlas_.width) * s, static_cast<float>(atlas_.height) * s, 0, img, getAlpha());
  nvgBeginPath(vg);
  nvgRect(vg, x, y, static_cast<float>(fr.w) * s, static_cast<float>(fr.h) * s);
  nvgFillPaint(vg, paint);
  nvgFill(vg);
}

// ---- small pieces -------------------------------------------------------------------------

brls::Box* bubble(const std::string& text, float maxWidth) {
  auto* b = new brls::Box(brls::Axis::ROW);
  b->setBackgroundColor(col::cream());
  b->setPadding(14, 20, 14, 20);
  b->setMaxWidth(maxWidth);
  auto* t = new Text("“" + text + "”", size::body, col::night(), Face::SemiBold);
  t->setShrink(1);
  b->addView(t);
  return b;
}

KeyCap::KeyCap(std::string key) : key_(std::move(key)) { setDimensions(34, 34); }

void KeyCap::draw(NVGcontext* vg, float x, float y, float w, float h, brls::Style, brls::FrameContext*) {
  nvgBeginPath(vg);
  nvgRoundedRect(vg, x, y, w, h, 4);
  nvgFillColor(vg, col::cream());
  nvgFill(vg);
  nvgFontFaceId(vg, fontId(Face::ExtraBold));
  nvgFontSize(vg, key_.size() > 1 ? 16 : 20);
  nvgFillColor(vg, col::night());
  nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
  nvgText(vg, x + w / 2, y + h / 2 + 1, key_.c_str(), nullptr);
}

brls::Box* toneChip(const std::string& tone, bool onAmber, const std::string& label) {
  auto* b = new brls::Box(brls::Axis::ROW);
  b->setAlignItems(brls::AlignItems::CENTER);
  b->setPadding(6, 12, 6, 10);
  if (onAmber) b->setBackgroundColor(col::night());
  std::string icon = tone == "warning" ? "warning" : tone;
  b->addView(new Sprite(iconAtlas(), icon, 2));
  auto* t = new Text(label.empty() ? tr("app.tone." + tone) : label, size::body, col::tone(tone), Face::SemiBold);
  t->setMarginLeft(10);
  b->addView(t);
  return b;
}

ProgressBar::ProgressBar() { setHeight(8); }

void ProgressBar::draw(NVGcontext* vg, float x, float y, float w, float h, brls::Style, brls::FrameContext*) {
  nvgBeginPath(vg);
  nvgRect(vg, x, y, w, h);
  nvgFillColor(vg, col::line());
  nvgFill(vg);
  float p = progress_ < 0 ? 0 : (progress_ > 1 ? 1 : progress_);
  nvgBeginPath(vg);
  nvgRect(vg, x, y, std::round(w * p), h);
  nvgFillColor(vg, col::amber());
  nvgFill(vg);
}

// ---- Row ----------------------------------------------------------------------------------

Row::Row(const std::string& icon, const std::string& title, const std::string& subtitle, brls::View* right, float height)
    : brls::Box(brls::Axis::ROW) {
  setAlignItems(brls::AlignItems::CENTER);
  setPadding(0, 24, 0, 24);
  setMinHeight(height);
  setMarginBottom(size::rowGap);
  setBackgroundColor(col::surface());
  setFocusable(true);
  setHideHighlight(true);
  if (!icon.empty()) {
    icon_ = new Sprite(iconAtlas(), icon, 3);
    icon_->setMarginRight(24);
    addView(icon_);
  }
  auto* texts = new brls::Box(brls::Axis::COLUMN);
  texts->setGrow(1);
  texts->setShrink(1);
  texts->setPadding(10, 0, 10, 0);
  title_ = new Text(title, size::heading - 2, col::cream(), Face::ExtraBold);
  texts->addView(title_);
  subtitle_ = new Text(subtitle, size::small + 2, col::muted());
  if (subtitle.empty()) subtitle_->setVisibility(brls::Visibility::GONE);
  texts->addView(subtitle_);
  addView(texts);
  rightSlot_ = new brls::Box(brls::Axis::ROW);
  rightSlot_->setAlignItems(brls::AlignItems::CENTER);
  rightSlot_->setMarginLeft(16);
  addView(rightSlot_);
  if (right) rightSlot_->addView(right);
  registerAction("", brls::BUTTON_A, [this](brls::View*) {
    if (onActivate_) onActivate_();
    return true;
  }, true, false, brls::SOUND_CLICK);
  addGestureRecognizer(new brls::TapGestureRecognizer(this, [this] {
    brls::Application::giveFocus(this);
    if (onActivate_) onActivate_();
  }));
}

void Row::setOnActivate(std::function<void()> fn) { onActivate_ = std::move(fn); }
void Row::setTitle(const std::string& t) { title_->setText(t); }
void Row::setSubtitle(const std::string& s) {
  subtitle_->setText(s);
  subtitle_->setVisibility(s.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
}
void Row::setIcon(const std::string& icon) {
  if (icon_) icon_->setFrame(icon);
}
void Row::setRight(brls::View* v) {
  rightSlot_->clearViews();
  if (v) rightSlot_->addView(v);
  paint(focused_);
}

void Row::paint(bool focused) {
  focused_ = focused;
  setBackgroundColor(focused ? col::amber() : col::surface());
  title_->setTextColor(focused ? col::night() : col::cream());
  subtitle_->setTextColor(focused ? col::night() : col::muted());
  if (icon_) icon_->setTinted(focused);
  // Texts on the right follow the row; chips keep their own night background.
  for (auto* v : rightSlot_->getChildren())
    if (auto* t = dynamic_cast<Text*>(v)) t->setTextColor(focused ? col::night() : col::cream());
}

void Row::onFocusGained() {
  brls::Box::onFocusGained();
  paint(true);
  if (onFocus_) onFocus_();
}

void Row::onFocusLost() {
  brls::Box::onFocusLost();
  paint(false);
}

// ---- HintBar ------------------------------------------------------------------------------

HintBar::HintBar() : brls::Box(brls::Axis::ROW) {
  setHeight(64);
  setBackgroundColor(col::surface());
  setAlignItems(brls::AlignItems::CENTER);
  setPadding(0, size::gutter, 0, size::gutter);
  left_ = new brls::Box(brls::Axis::ROW);
  left_->setGrow(1);
  left_->setAlignItems(brls::AlignItems::CENTER);
  addView(left_);
  note_ = new Text("", size::small, col::muted());
  note_->setSingleLine(true);
  addView(note_);
}

void HintBar::add(const std::string& key, const std::string& label, std::function<void()> fn) {
  auto* item = new brls::Box(brls::Axis::ROW);
  item->setAlignItems(brls::AlignItems::CENTER);
  item->setMarginRight(32);
  item->setPadding(8, 0, 8, 0);
  item->addView(new KeyCap(key));
  auto* t = new Text(label, size::small + 2, col::cream());
  t->setMarginLeft(10);
  t->setSingleLine(true);
  item->addView(t);
  item->addGestureRecognizer(new brls::TapGestureRecognizer(item, [fn] {
    if (fn) fn();
  }));
  left_->addView(item);
}

void HintBar::setNote(const std::string& note) { note_->setText(note); }
void HintBar::clear() { left_->clearViews(); }

// ---- Screen -------------------------------------------------------------------------------

Screen::Screen(const std::string& icon, const std::string& title) : icon_(icon), title_(title) {}

brls::View* Screen::createContentView() {
  root_ = new brls::Box(brls::Axis::COLUMN);
  root_->setDimensions(1280, 720);
  root_->setBackgroundColor(col::night());
  if (hasHeader_) {
    auto* header = new brls::Box(brls::Axis::ROW);
    header->setHeight(76);
    header->setAlignItems(brls::AlignItems::CENTER);
    header->setPadding(0, size::gutter, 0, size::gutter);
    if (!icon_.empty()) header->addView(new Sprite(iconAtlas(), icon_, 2));
    auto* t = new Text(title_, size::heading, col::cream(), Face::ExtraBold);
    t->setMarginLeft(16);
    t->setSingleLine(true);
    t->setGrow(1);
    t->setShrink(1);
    header->addView(t);
    headerNote_ = new Text("", size::small, col::muted());
    headerNote_->setSingleLine(true);
    header->addView(headerNote_);
    root_->addView(header);
  }
  body_ = new brls::Box(brls::Axis::COLUMN);
  body_->setGrow(1);
  body_->setShrink(1);
  root_->addView(body_);
  hints_ = new HintBar();
  root_->addView(hints_);
  build();
  return root_;
}

void Screen::onContentAvailable() {}

void Screen::setHeaderNote(const std::string& note) {
  if (headerNote_) headerNote_->setText(note);
}

void Screen::action(brls::ControllerButton button, const std::string& key, const std::string& label, std::function<void()> fn,
                    bool showHint) {
  root_->registerAction(label, button, [fn](brls::View*) {
    if (fn) fn();
    return true;
  }, true);
  if (showHint) hints_->add(key, label, fn);
}

void Screen::back() { brls::Application::popActivity(brls::TransitionAnimation::FADE); }

void Screen::onResume() {
  std::weak_ptr<char> alive = alive_;
  // brls::sync runs after the input that popped the screen above has been handled, so
  // the focus is already back. A screen popped in the meantime is skipped (weak_ptr);
  // one covered again (e.g. a modal callback that opened another message) waits for
  // the next onResume().
  brls::sync([this, alive] {
    if (alive.expired()) return;
    auto stack = brls::Application::getActivitiesStack();
    if (std::find(stack.begin(), stack.end(), this) == stack.end() || covered()) return;
    resumed();
    settled();
  });
}

bool Screen::covered() {
  auto stack = brls::Application::getActivitiesStack();
  auto it = std::find(stack.begin(), stack.end(), this);
  if (it == stack.end()) return false;
  for (++it; it != stack.end(); ++it)
    if (!(*it)->isHidden()) return true;  // an activity being popped is already hidden
  return false;
}

// ---- modal ----------------------------------------------------------------------------------

namespace {

class Modal : public brls::Activity {
 public:
  Modal(std::string title, std::string body, std::vector<std::pair<std::string, std::function<void()>>> buttons,
        bool column = false)
      : title_(std::move(title)), body_(std::move(body)), buttons_(std::move(buttons)), column_(column) {}
  bool isTranslucent() override { return true; }
  brls::View* createContentView() override {
    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setDimensions(1280, 720);
    root->setBackgroundColor(nvgRGBA(0, 0, 0, 170));
    root->setAlignItems(brls::AlignItems::CENTER);
    root->setJustifyContent(brls::JustifyContent::CENTER);
    auto* panel = new brls::Box(brls::Axis::COLUMN);
    panel->setWidth(800);
    panel->setBackgroundColor(col::surface());
    panel->setPadding(40, 44, 36, 44);
    if (!title_.empty()) {
      auto* t = new Text(title_, size::heading, col::cream(), Face::ExtraBold);
      t->setMarginBottom(16);
      panel->addView(t);
    }
    if (!body_.empty()) {
      auto* b = new Text(body_, size::body, col::cream());
      b->setMarginBottom(28);
      panel->addView(b);
    }
    auto* row = new brls::Box(column_ ? brls::Axis::COLUMN : brls::Axis::ROW);
    for (auto& btn : buttons_) {
      auto fn = btn.second;
      auto* r = new Row("", btn.first, "", nullptr, 64);
      if (!column_) {
        r->setGrow(1);
        r->setMarginRight(12);
      }
      r->setOnActivate([fn] {
        brls::Application::popActivity(brls::TransitionAnimation::NONE, [fn] {
          if (fn) fn();
        });
      });
      row->addView(r);
    }
    panel->addView(row);
    root->addView(panel);
    root->registerAction("", brls::BUTTON_B, [](brls::View*) {
      brls::Application::popActivity(brls::TransitionAnimation::NONE);
      return true;
    }, true);
    return root;
  }

 private:
  std::string title_, body_;
  std::vector<std::pair<std::string, std::function<void()>>> buttons_;
  bool column_ = false;
};

}  // namespace

void confirm(const std::string& title, const std::string& body, const std::string& yes, const std::string& no,
             std::function<void()> onYes) {
  brls::Application::pushActivity(new Modal(title, body, {{yes, std::move(onYes)}, {no, nullptr}}), brls::TransitionAnimation::NONE);
}

void confirmCancelFirst(const std::string& title, const std::string& body, const std::string& yes, const std::string& no,
                        std::function<void()> onYes) {
  brls::Application::pushActivity(new Modal(title, body, {{no, nullptr}, {yes, std::move(onYes)}}), brls::TransitionAnimation::NONE);
}

void choose(const std::string& title, std::vector<std::pair<std::string, std::function<void()>>> options) {
  options.push_back({tr("hints.cancel"), nullptr});
  brls::Application::pushActivity(new Modal(title, "", std::move(options), true), brls::TransitionAnimation::NONE);
}

void message(const std::string& text) {
  brls::Application::pushActivity(new Modal("", text, {{tr("hints.ok"), nullptr}}), brls::TransitionAnimation::NONE);
}

brls::ScrollingFrame* scroller(brls::Box* content) {
  auto* s = new brls::ScrollingFrame();
  s->setScrollingBehavior(brls::ScrollingBehavior::NATURAL);
  s->setContentView(content);
  s->setGrow(1);
  s->setShrink(1);
  return s;
}

}  // namespace faina::ui
