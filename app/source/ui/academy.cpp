// SPDX-License-Identifier: GPL-3.0-or-later
// Academy: the lessons, each with a short quiz.
#include <algorithm>

#include "faina/app/lesson.hpp"
#include "faina/app/quiz.hpp"
#include "ui/app_state.hpp"
#include "ui/screens.hpp"
#include "ui/widgets.hpp"

namespace faina::ui {

namespace {

std::string lessonsDir() { return ctx().res + "lessons"; }
std::string quizzesDir() { return ctx().res + "quizzes"; }

std::string lessonStatus(const std::string& id, int minutes) {
  std::string s = tr("app.host.minutes", {{"minutes", std::to_string(minutes)}});
  if (ctx().progress.lessonsRead.count(id)) s += "  ·  " + tr("app.academy.read");
  auto q = app::loadQuiz(quizzesDir(), ctx().locale, id);
  auto it = ctx().progress.quizBest.find(id);
  if (q && it != ctx().progress.quizBest.end())
    s += "  ·  " + tr("app.academy.quiz_best", {{"best", std::to_string(it->second)},
                                                {"total", std::to_string(q.value().questions.size())}});
  else
    s += "  ·  " + tr("app.academy.quiz_none");
  return s;
}

// Lesson text column: 1280 - side panel (340) - gutter - right padding.
constexpr float kLessonWidth = 1280 - 340 - size::gutter - 24;

// Hanging indent: "•" or "2." in a fixed column, the text wrapping beside it. Widths are
// explicit: a Label that grows and shrinks in a row can be measured as one line and cut.
brls::Box* listItem(const std::string& marker, const std::string& text) {
  auto* row = new brls::Box(brls::Axis::ROW);
  row->setMarginLeft(8);
  auto* m = new Text(marker, size::body, col::amber(), Face::SemiBold);
  m->setWidth(40);
  row->addView(m);
  auto* t = new Text(text, size::body, col::cream());
  t->setWidth(kLessonWidth - 8 - 40);
  row->addView(t);
  return row;
}

brls::Box* codeBlock(const std::string& text) {
  auto* box = new brls::Box(brls::Axis::COLUMN);
  box->setBackgroundColor(col::surface());
  box->setPadding(12, 16, 12, 16);
  box->setMarginTop(4);
  auto* t = new Text(text, size::small - 2, col::cream(), Face::Mono);
  t->setWidth(kLessonWidth - 32);
  box->addView(t);
  return box;
}

// Columns get width in proportion to their longest cell (clamped), cells wrap.
brls::Box* tableView(const std::vector<std::vector<std::string>>& rows) {
  std::size_t cols = 0;
  for (const auto& r : rows) cols = std::max(cols, r.size());
  std::vector<float> weight(cols, 6.f);
  for (const auto& r : rows)
    for (std::size_t c = 0; c < r.size(); ++c)
      weight[c] = std::max(weight[c], std::min(36.f, static_cast<float>(r[c].size())));
  float total = 0;
  for (float w : weight) total += w;
  const float width = kLessonWidth - 16;
  auto* table = new brls::Box(brls::Axis::COLUMN);
  table->setWidth(width);
  table->setMarginTop(4);
  for (std::size_t i = 0; i < rows.size(); ++i) {
    bool header = i == 0;
    auto* row = new brls::Box(brls::Axis::ROW);
    // Header raised, then rows alternating (brand tokens only).
    row->setBackgroundColor(header ? col::raised() : (i % 2 ? col::night() : col::surface()));
    for (std::size_t c = 0; c < cols; ++c) {
      const std::string& cell = c < rows[i].size() ? rows[i][c] : std::string();
      auto* box = new brls::Box(brls::Axis::COLUMN);
      box->setWidth(width * weight[c] / total);
      box->setPadding(8, 12, 8, 12);
      auto* t = new Text(cell, size::small + 2, header ? col::amber() : col::cream(), header ? Face::ExtraBold : Face::Regular);
      t->setWidth(width * weight[c] / total - 24);
      box->addView(t);
      row->addView(box);
    }
    table->addView(row);
  }
  table->setBorderColor(col::line());
  table->setBorderThickness(2);
  return table;
}

class AcademyScreen : public Screen {
 public:
  AcademyScreen() : Screen("learn", tr("app.academy.title")) {}
  void willAppear(bool reset) override {
    Screen::willAppear(reset);
    refresh();
  }

 protected:
  void build() override {
    auto* list = new brls::Box(brls::Axis::COLUMN);
    list->setPadding(8, size::gutter, 8, size::gutter);
    for (const auto& id : app::lessonOrder()) {
      app::Lesson l = app::loadLesson(lessonsDir(), ctx().locale, id);
      auto* r = new Row("learn", l.title, lessonStatus(id, l.minutes), nullptr, 80);
      r->setOnActivate([id] { pushLesson(id); });
      list->addView(r);
      rows_.push_back(r);
      ids_.push_back(id);
      minutes_.push_back(l.minutes);
    }
    body_->addView(scroller(list));
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    refresh();
  }
  void resumed() override { refresh(); }  // "read" and the best quiz score after a lesson

 private:
  void refresh() {
    for (std::size_t i = 0; i < rows_.size(); ++i) rows_[i]->setSubtitle(lessonStatus(ids_[i], minutes_[i]));
    if (hints_)
      hints_->setNote(tr("app.home.level", {{"level", std::to_string(ctx().progress.level())}, {"xp", std::to_string(ctx().progress.xp())}}));
  }
  std::vector<Row*> rows_;
  std::vector<std::string> ids_;
  std::vector<int> minutes_;
};

class LessonScreen : public Screen {
 public:
  explicit LessonScreen(app::Lesson l) : Screen("learn", l.title), lesson_(std::move(l)) {}

 protected:
  void build() override {
    setHeaderNote(tr("app.lesson.steps", {{"minutes", std::to_string(lesson_.minutes)}}));
    auto* main = new brls::Box(brls::Axis::ROW);
    main->setGrow(1);
    main->setShrink(1);
    auto* text = new brls::Box(brls::Axis::COLUMN);
    text->setPadding(8, 24, 24, size::gutter);
    bool first = true;
    for (const auto& b : lesson_.blocks) {
      brls::View* v = nullptr;
      switch (b.kind) {
        case app::LessonBlock::Kind::Heading: {
          bool sub = b.level >= 3;
          v = new Text(b.text, sub ? size::body : size::subheading, col::amber(), sub ? Face::SemiBold : Face::ExtraBold);
          v->setMarginTop(sub ? 6 : 12);
          break;
        }
        case app::LessonBlock::Kind::Bullet: v = listItem("•", b.text); break;
        case app::LessonBlock::Kind::Numbered: v = listItem(b.number, b.text); break;
        case app::LessonBlock::Kind::Code: v = codeBlock(b.text); break;
        case app::LessonBlock::Kind::Table: v = tableView(b.rows); break;
        case app::LessonBlock::Kind::Quote:
          v = new Text(b.text, size::body, col::muted(), Face::SemiBold);
          v->setMarginTop(8);
          break;
        default: v = new Text(b.text, size::body, col::cream()); break;
      }
      v->setMarginBottom(b.kind == app::LessonBlock::Kind::Table || b.kind == app::LessonBlock::Kind::Code ? 16 : 10);
      if (first) {
        // NATURAL scrolling needs a focusable view at the top of the frame.
        v->setFocusable(true);
        v->setHideHighlight(true);
        first = false;
      }
      text->addView(v);
    }
    auto* scroll = scroller(text);
    main->addView(scroll);
    auto* side = new brls::Box(brls::Axis::COLUMN);
    side->setWidth(340);
    side->setAlignItems(brls::AlignItems::CENTER);
    side->setPadding(8, size::gutter, 0, 0);
    auto* quiz = new Row("level", tr("app.lesson.start_quiz"), "", nullptr, 70);
    quiz->setOnActivate([id = lesson_.id] { pushQuiz(id); });
    side->addView(quiz);
    side->addView(bubble(mascotLine("study"), 300));
    auto* m = new Sprite(mascotAtlas(), "study", 4);
    m->setMarginTop(16);
    side->addView(m);
    main->addView(side);
    body_->addView(main);
    action(brls::BUTTON_Y, "Y", tr("app.nav.quiz"), [id = lesson_.id] { pushQuiz(id); });
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    if (ctx().progress.lessonsRead.insert(lesson_.id).second) persistProgress();
  }

 private:
  app::Lesson lesson_;
};

class QuizScreen : public Screen {
 public:
  QuizScreen(app::Quiz q, std::string title)
      : Screen("level", tr("app.quiz.title", {{"lesson", title}})), run_(std::move(q)) {}

 protected:
  void build() override {
    auto* main = new brls::Box(brls::Axis::ROW);
    main->setGrow(1);
    main->setPadding(16, size::gutter, 16, size::gutter);
    left_ = new brls::Box(brls::Axis::COLUMN);
    left_->setWidth(560);
    left_->setMarginRight(32);
    main->addView(left_);
    choices_ = new brls::Box(brls::Axis::COLUMN);
    choices_->setGrow(1);
    main->addView(choices_);
    body_->addView(main);
    // After an answer A (on the focused choice, or the root when focus is elsewhere) and
    // R both go on (#68). The hint bar is rebuilt by updateHints().
    action(brls::BUTTON_A, "A", "", [this] { advance(); }, false);
    action(brls::BUTTON_RB, "R", tr("app.nav.next"), [this] { advance(); }, false);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); }, false);
    show();
  }

 private:
  void updateHints() {
    hints_->clear();
    bool answered = !run_.finished() && run_.answered(run_.current()) >= 0;
    if (run_.finished()) hints_->add("A", tr("app.nav.back"), [this] { back(); });
    else if (answered) hints_->add("A", tr("app.nav.next"), [this] { advance(); });
    else hints_->add("A", tr("app.nav.answer"), nullptr);
    hints_->add("B", tr("app.nav.back"), [this] { back(); });
  }

  void show() {
    shownAtUs_ = static_cast<long long>(brls::getCPUTimeUsec());
    left_->clearViews();
    choices_->clearViews();
    const auto& qs = run_.quiz().questions;
    if (run_.finished()) {
      int correct = run_.correct();
      bool best = ctx().progress.recordQuiz(run_.quiz().lesson, correct);
      if (best) persistProgress();
      setHeaderNote(tr("app.quiz.done"));
      left_->addView(new Text(tr("app.quiz.score", {{"correct", std::to_string(correct)}, {"total", std::to_string(qs.size())}}),
                              size::title, col::cream(), Face::ExtraBold));
      if (best) left_->addView(new Text(tr("app.quiz.best", {{"xp", std::to_string(correct * 20)}}), size::body, col::amber()));
      bool good = correct * 2 >= static_cast<int>(qs.size()) + 1;
      auto* b = bubble(mascotLine(good ? "quiz_good" : "quiz_bad"), 520);
      b->setMarginTop(24);
      left_->addView(b);
      choices_->addView(new Sprite(mascotAtlas(), good ? "happy" : "study", 4));
      auto* again = new Row("learn", tr("app.nav.back"), "", nullptr, 70);
      again->setOnActivate([this] { back(); });
      choices_->addView(again);
      brls::Application::giveFocus(again);
      updateHints();
      return;
    }
    const app::Question& q = qs[run_.current()];
    setHeaderNote(tr("app.quiz.step", {{"n", std::to_string(run_.current() + 1)}, {"total", std::to_string(qs.size())}}));
    left_->addView(new Text(q.question, size::heading, col::cream(), Face::ExtraBold));
    feedback_ = new brls::Box(brls::Axis::COLUMN);
    feedback_->setMarginTop(20);
    left_->addView(feedback_);
    Row* firstRow = nullptr;
    for (std::size_t i = 0; i < q.choices.size(); ++i) {
      auto* r = new Row("", q.choices[i], "", nullptr, 64);
      int choice = static_cast<int>(i);
      r->setOnActivate([this, choice] { answer(choice); });
      choices_->addView(r);
      if (!firstRow) firstRow = r;
      rows_.push_back(r);
    }
    if (firstRow) brls::Application::giveFocus(firstRow);
    updateHints();
  }

  void answer(int choice) {
    if (run_.finished()) return;
    if (run_.answered(run_.current()) >= 0) {
      advance();
      return;
    }
    // The press that showed this question must not also answer it (borealis does not
    // repeat A on rows, this also covers a tap that lands during the change).
    if (static_cast<long long>(brls::getCPUTimeUsec()) - shownAtUs_ < 300'000) return;
    const app::Question& q = run_.quiz().questions[run_.current()];
    bool right = run_.answer(choice);
    feedback_->clearViews();
    feedback_->addView(new Text(right ? tr("app.quiz.right") : tr("app.quiz.wrong", {{"answer", q.choices[q.answer]}}), size::body,
                                right ? col::mint() : col::coral(), Face::ExtraBold));
    auto* ex = new Text(q.explain, size::body, col::cream());
    ex->setMarginTop(8);
    feedback_->addView(ex);
    auto* src = new Text(tr("app.quiz.source", {{"source", q.source}}), size::small, col::muted());
    src->setMarginTop(8);
    feedback_->addView(src);
    for (std::size_t i = 0; i < rows_.size(); ++i) {
      if (static_cast<int>(i) == q.answer) rows_[i]->setRight(toneChip("ok", true, tr("app.quiz.chip_right")));
      else if (static_cast<int>(i) == choice) rows_[i]->setRight(toneChip("risk", true, tr("app.quiz.chip_wrong")));
    }
    updateHints();
  }

  // Next question, once the current one is answered. Deferred to the next frame: the
  // press runs inside the focused row's action, and show() deletes that row.
  void advance() {
    if (run_.finished() || run_.answered(run_.current()) < 0 || advancing_) return;
    advancing_ = true;
    brls::sync([this] {
      advancing_ = false;
      if (run_.finished() || run_.answered(run_.current()) < 0) return;
      run_.next();
      rows_.clear();
      show();
    });
  }

  app::QuizRun run_;
  brls::Box *left_ = nullptr, *choices_ = nullptr, *feedback_ = nullptr;
  std::vector<Row*> rows_;
  long long shownAtUs_ = 0;
  bool advancing_ = false;
};

}  // namespace

void pushAcademy() { brls::Application::pushActivity(new AcademyScreen()); }

void pushLesson(const std::string& id) {
  app::Lesson l = app::loadLesson(lessonsDir(), ctx().locale, id);
  if (l.title.empty()) return;
  brls::Application::pushActivity(new LessonScreen(std::move(l)));
}

void pushQuiz(const std::string& lesson) {
  auto q = app::loadQuiz(quizzesDir(), ctx().locale, lesson);
  if (!q) {
    message(tr("app.quiz.missing"));
    return;
  }
  app::Lesson l = app::loadLesson(lessonsDir(), ctx().locale, lesson);
  brls::Application::pushActivity(new QuizScreen(std::move(q.value()), l.title));
}

}  // namespace faina::ui
