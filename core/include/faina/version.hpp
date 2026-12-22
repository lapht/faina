// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace faina {

// Engine version, e.g. "0.1.0-dev".
const char* version();
// Short git commit the build was made from, or "unknown".
const char* commit();
// Date of the bundled Mozilla CA list (data/ca/cacert.json), e.g. "2026-12-03".
const char* caBundleDate();
// Version of the JSON report schema written by exportReport().
constexpr int kReportSchemaVersion = 1;

}  // namespace faina
