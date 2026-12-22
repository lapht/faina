// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Offline CTF-style challenges solved with the toolbox. Data (puzzle input, tool,
// SHA-256 of the expected answer) in content/challenges/challenges.json; the story and
// hints are translated in resources/i18n/<locale>/challenge.json.

#include <string>
#include <vector>

#include "faina/message.hpp"

namespace faina::app {

struct Challenge {
  std::string id;
  std::string tool;    // toolbox tool that solves it: "base64", "url", "jwt", "hash", "subnet", ...
  std::string lesson;  // related lesson
  std::vector<std::string> inputs;  // material shown to the player
  std::string answerSha256;         // of the normalized answer
};

// Errors: error.challenges_invalid.
Result<std::vector<Challenge>> parseChallenges(const std::string& json);
Result<std::vector<Challenge>> loadChallenges(const std::string& challengesDir);

// Trims spaces and lowercases ASCII, so "FAINA{x} " and "faina{x}" are the same answer.
std::string normalizeAnswer(const std::string& answer);
bool checkAnswer(const Challenge& c, const std::string& answer);

}  // namespace faina::app
