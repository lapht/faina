// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// A screen with a list on the left and the detail of the focused row on the right,
// used by the case log and the network tools (0.2). Rows react to touch and to A;
// the detail follows the focus.

#include <functional>
#include <string>
#include <vector>

#include "ui/widgets.hpp"

namespace faina::ui {

class PaneScreen : public Screen {
 public:
  PaneScreen(const std::string& icon, const std::string& title) : Screen(icon, title) {}
  ~PaneScreen() override;

 protected:
  // Builds the two panes into body_; call from build().
  void buildPanes(float listWidth = 540);
  // Removes every row; the detail stays until the next focus. Safe at any moment (from
  // resumed(), a modal's callback, a job's timer while a modal is open): the old rows
  // are detached, not freed, while borealis may still point at one of them (the current
  // focus, or the focus it saved when a modal was pushed). They are freed once the
  // focus is on a new row and nothing is shown above this screen.
  void clearList();
  // Adds a row. `detail` fills the right pane when the row gets the focus.
  Row* addRow(const std::string& icon, const std::string& title, const std::string& subtitle, std::function<void()> activate,
              std::function<void()> detail, float height = 76);
  // A section title between rows (not focusable).
  void addSection(const std::string& title);
  // A paragraph above the rows (not focusable), e.g. a privacy notice.
  void addListNote(const std::string& text, NVGcolor color);
  // Remembers the row; moves the focus there unless something is shown above this
  // screen (then settled() does it when the screen is uncovered).
  void focusRow(std::size_t index);
  void settled() override;
  std::size_t focusedRow() const { return focused_; }
  std::size_t rowCount() const { return rows_.size(); }

  // Right pane.
  void clearDetail();
  void detailTitle(const std::string& t);
  void heading(const std::string& t);
  void para(const std::string& t, Face face = Face::Regular, NVGcolor c = col::cream());
  void chip(const std::string& tone, const std::string& label = "");

  brls::Box* list_ = nullptr;
  brls::Box* detail_ = nullptr;
  std::vector<Row*> rows_;
  std::size_t focused_ = 0;
  float listWidth_ = 540;

 private:
  bool inOldRows(brls::View* v) const;
  void releaseOldRows();
  std::vector<brls::View*> old_;  // detached list views not freed yet
};

// "2026-01-01T10:20:00Z" -> "2026-01-01 10:20 UTC"; "" -> the "no time" text.
std::string shortTime(const std::string& iso);

}  // namespace faina::ui
