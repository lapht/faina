// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/panes.hpp"

#include "ui/app_state.hpp"

namespace faina::ui {

void PaneScreen::buildPanes(float listWidth) {
  auto* main = new brls::Box(brls::Axis::ROW);
  main->setGrow(1);
  main->setShrink(1);
  listWidth_ = listWidth;
  list_ = new brls::Box(brls::Axis::COLUMN);
  list_->setWidth(listWidth);
  list_->setPadding(0, 0, 16, size::gutter);
  auto* left = scroller(list_);
  left->setWidth(listWidth + size::gutter);
  left->setGrow(0);
  main->addView(left);
  detail_ = new brls::Box(brls::Axis::COLUMN);
  detail_->setPadding(0, size::gutter, 24, 40);
  main->addView(scroller(detail_));
  body_->addView(main);
}

void PaneScreen::clearList() {
  list_->clearViews();
  rows_.clear();
  focused_ = 0;
}

Row* PaneScreen::addRow(const std::string& icon, const std::string& title, const std::string& subtitle,
                        std::function<void()> activate, std::function<void()> detail, float height) {
  auto* r = new Row(icon, title, subtitle, nullptr, height);
  std::size_t index = rows_.size();
  if (activate) r->setOnActivate(std::move(activate));
  r->setOnFocus([this, index, detail] {
    focused_ = index;
    if (detail) detail();
  });
  list_->addView(r);
  rows_.push_back(r);
  return r;
}

void PaneScreen::addSection(const std::string& title) {
  auto* t = new Text(title, size::small, col::amber(), Face::ExtraBold);
  t->setMargins(rows_.empty() ? 4 : 14, 0, 4, 0);
  list_->addView(t);
}

void PaneScreen::addListNote(const std::string& text, NVGcolor color) {
  auto* t = new Text(text, size::small, color);
  t->setWidth(listWidth_ - size::gutter);  // the list box width includes its left padding
  t->setMarginBottom(8);
  list_->addView(t);
}

void PaneScreen::focusRow(std::size_t index) {
  if (rows_.empty()) return;
  if (index >= rows_.size()) index = rows_.size() - 1;
  brls::Application::giveFocus(rows_[index]);
}

void PaneScreen::clearDetail() { detail_->clearViews(); }

void PaneScreen::detailTitle(const std::string& t) {
  detail_->addView(new Text(t, size::title - 8, col::cream(), Face::ExtraBold));
}

void PaneScreen::heading(const std::string& t) {
  auto* h = new Text(t, size::body, col::amber(), Face::ExtraBold);
  h->setMarginTop(16);
  h->setMarginBottom(4);
  detail_->addView(h);
}

void PaneScreen::para(const std::string& t, Face face, NVGcolor c) {
  auto* p = new Text(t, size::body, c, face);
  p->setMarginBottom(2);
  detail_->addView(p);
}

void PaneScreen::chip(const std::string& tone, const std::string& label) {
  auto* c = toneChip(tone, true, label);
  c->setMarginTop(6);
  detail_->addView(c);
}

std::string shortTime(const std::string& iso) {
  if (iso.size() < 16 || iso[10] != 'T') return iso.empty() ? tr("case.no_time") : iso;
  return iso.substr(0, 10) + " " + iso.substr(11, 5) + " UTC";
}

}  // namespace faina::ui
