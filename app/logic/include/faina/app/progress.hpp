// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Learning progress (lessons read, quiz scores, challenges solved), saved as
// progress.json in the data folder.

#include <map>
#include <optional>
#include <set>
#include <string>

#include "faina/app/storage.hpp"

namespace faina::app {

struct Progress {
  std::set<std::string> lessonsRead;
  std::map<std::string, int> quizBest;  // lesson id -> best number of correct answers
  std::set<std::string> challengesSolved;

  int xp() const;     // 10 per lesson, 20 per best correct answer, 50 per challenge
  int level() const;  // 1 + xp / 100
  // Records a quiz result; returns true if it is a new best.
  bool recordQuiz(const std::string& lesson, int correct);
};

std::string progressToJson(const Progress& p);
std::optional<Progress> progressFromJson(const std::string& text);

struct LoadedProgress {
  Progress progress;
  Recovered from = Recovered::None;
};
LoadedProgress loadProgress(const std::string& dataDir);
bool saveProgress(const std::string& dataDir, const Progress& p);

}  // namespace faina::app
