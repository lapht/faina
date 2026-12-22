// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>

namespace faina::ui {

// An empty first activity under everything else. borealis never pops the first activity
// (Application::popActivity returns false when the stack has one), so the notice and
// the home screen must not be it (#64).
void pushRoot();
void pushNotice();
void pushHome();
void startScan();  // asks for confirmation, then shows the scan screen
void pushScan();
void pushHost(std::size_t index);
void pushAcademy();
void pushLesson(const std::string& id);
void pushQuiz(const std::string& lesson);
void pushChallenges();
void pushChallenge(const std::string& id);
void pushToolbox();
void pushTool(const std::string& tool, const std::string& input = {});
void pushDiagnostics();
void pushSettings();
void pushLicenses();

// Mascot line + sprite for a situation (brand/BRAND.md, "Mascot").
std::string mascotLine(const std::string& id);

}  // namespace faina::ui
