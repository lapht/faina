// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/challenges.hpp"

#include <nlohmann/json.hpp>

#include "faina/app/storage.hpp"
#include "faina/toolbox.hpp"

namespace faina::app {

Result<std::vector<Challenge>> parseChallenges(const std::string& text) {
  auto bad = Result<std::vector<Challenge>>::fail("error.challenges_invalid");
  auto j = nlohmann::json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object() || !j.contains("challenges") || !j["challenges"].is_array()) return bad;
  std::vector<Challenge> out;
  for (const auto& c : j["challenges"]) {
    if (!c.is_object()) return bad;
    for (const char* k : {"id", "tool", "lesson", "answer_sha256"})
      if (!c.contains(k) || !c[k].is_string()) return bad;
    Challenge x;
    x.id = c["id"].get<std::string>();
    x.tool = c["tool"].get<std::string>();
    x.lesson = c["lesson"].get<std::string>();
    x.answerSha256 = c["answer_sha256"].get<std::string>();
    if (x.answerSha256.size() != 64) return bad;
    if (!c.contains("inputs") || !c["inputs"].is_array()) return bad;
    for (const auto& i : c["inputs"]) {
      if (!i.is_string()) return bad;
      x.inputs.push_back(i.get<std::string>());
    }
    out.push_back(std::move(x));
  }
  if (out.empty()) return bad;
  return out;
}

Result<std::vector<Challenge>> loadChallenges(const std::string& challengesDir) {
  auto text = readFile(joinPath(challengesDir, "challenges.json"), 256 * 1024);
  if (!text) return Result<std::vector<Challenge>>::fail("error.challenges_invalid");
  return parseChallenges(*text);
}

std::string normalizeAnswer(const std::string& answer) {
  auto b = answer.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return {};
  auto e = answer.find_last_not_of(" \t\r\n");
  std::string s = answer.substr(b, e - b + 1);
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return s;
}

bool checkAnswer(const Challenge& c, const std::string& answer) {
  auto h = toolbox::hash("sha256", normalizeAnswer(answer));
  return h && h.value() == c.answerSha256;
}

}  // namespace faina::app
