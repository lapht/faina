// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/progress.hpp"

#include <nlohmann/json.hpp>

namespace faina::app {

namespace {
const char* kFile = "progress.json";

bool validId(const std::string& id) {
  if (id.empty() || id.size() > 64) return false;
  for (char c : id)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
  return true;
}

bool readIdSet(const nlohmann::json& j, const char* key, std::set<std::string>& out) {
  if (!j.contains(key)) return true;
  if (!j[key].is_array() || j[key].size() > 1000) return false;
  for (const auto& v : j[key]) {
    if (!v.is_string() || !validId(v.get<std::string>())) return false;
    out.insert(v.get<std::string>());
  }
  return true;
}
}  // namespace

int Progress::xp() const {
  int total = static_cast<int>(lessonsRead.size()) * 10 + static_cast<int>(challengesSolved.size()) * 50;
  for (const auto& kv : quizBest) total += kv.second * 20;
  return total;
}

int Progress::level() const { return 1 + xp() / 100; }

bool Progress::recordQuiz(const std::string& lesson, int correct) {
  auto it = quizBest.find(lesson);
  if (it != quizBest.end() && it->second >= correct) return false;
  quizBest[lesson] = correct;
  return true;
}

std::string progressToJson(const Progress& p) {
  nlohmann::json j;
  j["schema"] = 1;
  j["lessons_read"] = p.lessonsRead;
  j["quiz_best"] = p.quizBest;
  j["challenges_solved"] = p.challengesSolved;
  return j.dump(2) + "\n";
}

std::optional<Progress> progressFromJson(const std::string& text) {
  auto j = nlohmann::json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return std::nullopt;
  if (!j.contains("schema") || !j["schema"].is_number_integer() || j["schema"].get<int>() != 1) return std::nullopt;
  Progress p;
  if (!readIdSet(j, "lessons_read", p.lessonsRead) || !readIdSet(j, "challenges_solved", p.challengesSolved))
    return std::nullopt;
  if (j.contains("quiz_best")) {
    if (!j["quiz_best"].is_object() || j["quiz_best"].size() > 1000) return std::nullopt;
    for (auto it = j["quiz_best"].begin(); it != j["quiz_best"].end(); ++it) {
      if (!validId(it.key()) || !it.value().is_number_integer()) return std::nullopt;
      int v = it.value().get<int>();
      if (v < 0 || v > 100) return std::nullopt;
      p.quizBest[it.key()] = v;
    }
  }
  return p;
}

LoadedProgress loadProgress(const std::string& dataDir) {
  LoadedProgress out;
  auto text = readWithRecovery(joinPath(dataDir, kFile), [](const std::string& t) { return progressFromJson(t).has_value(); },
                               &out.from);
  if (text) out.progress = *progressFromJson(*text);
  return out;
}

bool saveProgress(const std::string& dataDir, const Progress& p) {
  return writeFileAtomic(joinPath(dataDir, kFile), progressToJson(p));
}

}  // namespace faina::app
