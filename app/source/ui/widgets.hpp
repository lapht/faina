// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Building blocks drawn in Faina's style on top of borealis views.

#include <borealis.hpp>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ui/style.hpp"

namespace faina::ui {

// Label with a chosen face.
class Text : public brls::Label {
 public:
  Text(const std::string& text, float size, NVGcolor color, Face face = Face::Regular);
  void setFace(Face f);
};

// A PNG atlas (brand/*/atlas.png + atlas.json) drawn with nearest-neighbour filtering.
// `tinted` is a copy where the main (cream) tone becomes night, for icons on an amber
// selection; the accent stays amber (brand/BRAND.md, "Icons").
struct Atlas {
  int image = -1, tinted = -1;
  int width = 0, height = 0;
  struct Frame {
    int x, y, w, h;
  };
  std::map<std::string, Frame> frames;
  bool has(const std::string& f) const { return frames.count(f) != 0; }
};
// Loaded once after borealis initialises the graphics.
void loadAtlases(const std::string& resourcesDir);
Atlas& iconAtlas();
Atlas& mascotAtlas();
// A whole PNG as a one-frame atlas (scenes), cached by path.
Atlas& pictureAtlas(const std::string& path);

// One frame of an atlas, scaled by a whole number. Optional frame animation.
class Sprite : public brls::View {
 public:
  Sprite(Atlas& atlas, const std::string& frame, int scale);
  void setFrame(const std::string& frame);
  void setAnimation(std::vector<std::string> frames, int msPerFrame);
  void setTinted(bool t) { tinted_ = t; }
  void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style, brls::FrameContext* ctx) override;

 private:
  Atlas& atlas_;
  std::string frame_;
  int scale_;
  bool tinted_ = false;
  std::vector<std::string> anim_;
  int msPerFrame_ = 0;
};

// Speech bubble with the mascot's line (cream on night text, square corners).
brls::Box* bubble(const std::string& text, float maxWidth);

// "A" glyph drawn as a cream key cap with the letter: no Nintendo font needed.
class KeyCap : public brls::View {
 public:
  explicit KeyCap(std::string key);
  void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style, brls::FrameContext* ctx) override;

 private:
  std::string key_;
};

// Severity chip: icon + word + colour, never colour alone.
// Icon + word for a tone. The word is "app.tone.<tone>" unless `label` is given (e.g. a
// quiz answer is "right", not "OK").
brls::Box* toneChip(const std::string& tone, bool onAmber = false, const std::string& label = "");

class ProgressBar : public brls::View {
 public:
  ProgressBar();
  void setProgress(float p) { progress_ = p; }
  void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style, brls::FrameContext* ctx) override;

 private:
  float progress_ = 0;
};

// Focusable row: icon, title, subtitle, optional right view. Amber when selected.
class Row : public brls::Box {
 public:
  Row(const std::string& icon, const std::string& title, const std::string& subtitle, brls::View* right = nullptr,
      float height = 88);
  void setOnActivate(std::function<void()> fn);
  void activate() {
    if (onActivate_) onActivate_();
  }
  void setOnFocus(std::function<void()> fn) { onFocus_ = std::move(fn); }
  void setTitle(const std::string& t);
  std::string title() const { return title_->getFullText(); }
  void setSubtitle(const std::string& s);
  void setRight(brls::View* v);
  void setIcon(const std::string& icon);
  void onFocusGained() override;
  void onFocusLost() override;

 private:
  void paint(bool focused);
  Sprite* icon_ = nullptr;
  Text* title_ = nullptr;
  Text* subtitle_ = nullptr;
  brls::Box* rightSlot_ = nullptr;
  std::function<void()> onActivate_, onFocus_;
  bool focused_ = false;
};

// Bottom bar: key caps with labels (tappable) and a note on the right.
class HintBar : public brls::Box {
 public:
  HintBar();
  void add(const std::string& key, const std::string& label, std::function<void()> fn);
  void setNote(const std::string& note);
  void clear();

 private:
  brls::Box* left_;
  Text* note_;
};

// Base screen: header (icon, title, right text), body, hint bar. Buttons are
// registered on the root so they work wherever the focus is.
class Screen : public brls::Activity {
 public:
  Screen(const std::string& icon, const std::string& title);
  brls::View* createContentView() override;
  void onContentAvailable() override;
  // borealis calls onResume(), not willAppear(), on the activity below a popped one:
  // screens that show saved state refresh in resumed() (#65). onResume() runs before
  // borealis gives the focus back to the view it saved at the push, so resumed() is
  // deferred until that pop is over and runs only if this screen is still uncovered:
  // rebuilding inside onResume() handed the focus to a row already queued for deletion.
  void onResume() override;
  const std::string& screenTitle() const { return title_; }

 protected:
  virtual void build() = 0;  // fill body_ and hints_
  virtual void resumed() {}  // back on top after the screen above was closed
  virtual void settled() {}  // after resumed(): the focus is back on this screen
  // True while another activity is shown above this one (a modal, a pushed screen);
  // false when this screen is on top, being uncovered, or not on the stack yet.
  bool covered();
  void setHeaderNote(const std::string& note);
  void action(brls::ControllerButton button, const std::string& key, const std::string& label, std::function<void()> fn,
              bool showHint = true);
  void back();
  brls::Box* root_ = nullptr;
  brls::Box* body_ = nullptr;
  HintBar* hints_ = nullptr;
  std::string icon_, title_;
  Text* headerNote_ = nullptr;
  bool hasHeader_ = true;

 private:
  std::shared_ptr<char> alive_ = std::make_shared<char>(0);  // expires with the screen
};

// Modal confirmation drawn as a panel over a dimmed screen.
void confirm(const std::string& title, const std::string& body, const std::string& yes, const std::string& no,
             std::function<void()> onYes);
// The same with "no" first and focused, for actions that must not start by a double A
// press (a USB run, #23).
void confirmCancelFirst(const std::string& title, const std::string& body, const std::string& yes, const std::string& no,
                        std::function<void()> onYes);
// A list of choices in a panel, one per row, plus Cancel (B also cancels).
void choose(const std::string& title, std::vector<std::pair<std::string, std::function<void()>>> options);
// Short message in a panel with one OK button.
void message(const std::string& text);

// Scrollable column (focusable, for long text).
brls::ScrollingFrame* scroller(brls::Box* content);

}  // namespace faina::ui
