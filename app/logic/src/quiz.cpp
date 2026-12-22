// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/quiz.hpp"

#include <nlohmann/json.hpp>

#include "faina/app/storage.hpp"
#include "faina/text.hpp"

namespace faina::app {

Result<Quiz> parseQuiz(const std::string& lesson, const std::string& text) {
  auto bad = Result<Quiz>::fail("error.quiz_invalid", {{"lesson", lesson}});
  auto j = nlohmann::json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object() || !j.contains("questions") || !j["questions"].is_array()) return bad;
  Quiz q;
  q.lesson = lesson;
  for (const auto& item : j["questions"]) {
    if (!item.is_object()) return bad;
    Question x;
    for (const char* k : {"id", "question", "explain", "source"})
      if (!item.contains(k) || !item[k].is_string()) return bad;
    x.id = item["id"].get<std::string>();
    x.question = sanitizeForDisplay(item["question"].get<std::string>(), 400);
    x.explain = sanitizeForDisplay(item["explain"].get<std::string>(), 600);
    x.source = sanitizeForDisplay(item["source"].get<std::string>(), 200);
    if (!item.contains("choices") || !item["choices"].is_array()) return bad;
    for (const auto& c : item["choices"]) {
      if (!c.is_string()) return bad;
      x.choices.push_back(sanitizeForDisplay(c.get<std::string>(), 160));
    }
    if (x.choices.size() < 2 || x.choices.size() > 4) return bad;
    if (!item.contains("answer") || !item["answer"].is_number_integer()) return bad;
    x.answer = item["answer"].get<int>();
    if (x.answer < 0 || x.answer >= static_cast<int>(x.choices.size())) return bad;
    q.questions.push_back(std::move(x));
  }
  if (q.questions.empty() || q.questions.size() > 10) return bad;
  return q;
}

Result<Quiz> loadQuiz(const std::string& quizzesDir, const std::string& locale, const std::string& lesson) {
  for (const std::string& l : {locale, std::string("en-US")}) {
    if (auto text = readFile(joinPath(joinPath(quizzesDir, l), lesson + ".json"), 128 * 1024)) {
      auto q = parseQuiz(lesson, *text);
      if (q) q.value().locale = l;
      return q;
    }
  }
  return Result<Quiz>::fail("error.quiz_missing", {{"lesson", lesson}});
}

bool QuizRun::answer(int choice) {
  if (finished() || answers_[current_] >= 0) return false;
  answers_[current_] = choice;
  return choice == quiz_.questions[current_].answer;
}

void QuizRun::next() {
  if (!finished() && answers_[current_] >= 0) ++current_;
}

int QuizRun::correct() const {
  int n = 0;
  for (std::size_t i = 0; i < answers_.size(); ++i)
    if (answers_[i] == quiz_.questions[i].answer) ++n;
  return n;
}

}  // namespace faina::app
