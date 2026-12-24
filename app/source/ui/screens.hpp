// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "faina/app/case_log.hpp"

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
// Case log (#29).
void pushCases();
// "Your network" (0.2) and its tools.
void pushNetwork();
void pushTrust(std::size_t focus = 0);
void pushUpnp();
void pushPrivacy();
void pushDns();
void pushGuest();
// USB Script Studio (0.3).
void pushStudio();
void setDnsTourNames(const std::vector<std::string>& names);
void setDnsTourOther(const std::string& endpoint);
void startDnsTour();  // screenshots: "Compare now" on the open DNS screen  // focus: row to select (screenshots)
bool openCase(const std::string& id);
void pushCompareLatest(const std::string& id);
// Adds an exported report to case `id` (empty: a new case titled `newTitle`). Returns
// the case id, or "" after telling the user why not.
std::string addReportToCase(const std::string& id, const std::string& reportJson, const std::string& newTitle);
// Asks which case (a new one or one of the latest) and calls `then` with its id ("" = new).
// Saves a tool result into a case the user picks; `build` gets the case's reveal choice.
void saveInspection(const std::string& tool, const std::function<app::ojson(bool reveal)>& build, const std::string& newTitle);
void chooseCaseFor(const std::string& what, std::function<void(const std::string& id)> then);

// Mascot line + sprite for a situation (brand/BRAND.md, "Mascot").
std::string mascotLine(const std::string& id);

}  // namespace faina::ui
