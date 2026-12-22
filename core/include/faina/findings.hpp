// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Catalog of every finding the core can emit. Tests check that each entry has
// English strings (finding.<id>.title/explain/fix) using only declared params,
// and that its lesson exists in content/lessons/en-US.

#include <string>
#include <vector>

#include "faina/message.hpp"

namespace faina {

struct FindingInfo {
  const char* id;
  Severity severity;
  const char* lesson;
  std::vector<std::string> params;  // placeholder names available to translations
};

const std::vector<FindingInfo>& findingCatalog();

// Brand tone for a severity (brand/tokens.json "severity"): "risk", "warning" or
// "info". "ok" is for checks that passed, never for a finding.
// See docs/decisions/0015-severity-tones.md.
const char* severityTone(Severity s);
const FindingInfo* findFindingInfo(const std::string& id);

// Builds a finding from the catalog (severity and lesson come from there).
Finding makeFinding(const std::string& id, Params params, std::string target, std::string evidence = {});

}  // namespace faina
