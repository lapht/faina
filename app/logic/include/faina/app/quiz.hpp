// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Short quizzes, one file per lesson and language: content/quizzes/<locale>/<lesson>.json.
// Same question ids, number of choices, answer and source in every language
// (tools/check_i18n.py checks it in CI).

#include <string>
#include <vector>

#include "faina/message.hpp"

namespace faina::app {

struct Question {
  std::string id;
  std::string question;
  std::vector<std::string> choices;  // 2 to 4
  int answer = 0;                    // index into choices
  std::string explain;
  std::string source;                // where the fact comes from (RFC, OWASP, ...)
};

struct Quiz {
  std::string lesson;
  std::string locale;
  std::vector<Question> questions;
};

// Errors: error.quiz_invalid{lesson}.
Result<Quiz> parseQuiz(const std::string& lesson, const std::string& json);
// <dir>/<locale>/<lesson>.json, falling back to en-US. Errors: error.quiz_missing{lesson}.
Result<Quiz> loadQuiz(const std::string& quizzesDir, const std::string& locale, const std::string& lesson);

// A quiz in progress.
class QuizRun {
 public:
  explicit QuizRun(Quiz quiz) : quiz_(std::move(quiz)), answers_(quiz_.questions.size(), -1) {}
  const Quiz& quiz() const { return quiz_; }
  std::size_t current() const { return current_; }
  bool finished() const { return current_ >= quiz_.questions.size(); }
  // Records the answer to the current question; true if correct.
  bool answer(int choice);
  // Moves to the next question (only after answering).
  void next();
  int answered(std::size_t q) const { return answers_[q]; }
  int correct() const;

 private:
  Quiz quiz_;
  std::vector<int> answers_;
  std::size_t current_ = 0;
};

}  // namespace faina::app
