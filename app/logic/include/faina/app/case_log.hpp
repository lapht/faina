// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Case log (#29): an investigation that holds reports (schema v1, embedded as they
// were exported), user notes, a status for each finding, and the results of the
// network tools. Saved as cases/<id>.json in the data folder (schema:
// docs/schema/case-v1.schema.json, decision 0024).
//
// - Writes go through writeFileAtomic: a power loss leaves the old or the new file.
// - Older formats are migrated when read; the original file is copied to
//   <id>.json.v<N>.orig before the first save in the new format. A newer or broken
//   file is never rewritten: loading fails with an error id and the bytes stay.
// - Cases are plain JSON on the SD card, not encrypted (the app says so).
// - Values that tools mark as personal (#28) are stored masked unless the user
//   chose to keep them (Case::revealValues): see maskValue().

#include <cstdint>
#include <functional>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

#include "faina/app/storage.hpp"
#include "faina/compare.hpp"
#include "faina/message.hpp"

namespace faina::app {

constexpr int kCaseSchemaVersion = 1;
constexpr std::size_t kMaxCaseBytes = 8u << 20;
constexpr std::size_t kMaxCaseReports = 12;
constexpr std::size_t kMaxCaseNotes = 100;
constexpr std::size_t kMaxCaseNoteBytes = 1000;
constexpr std::size_t kMaxCaseTitleBytes = 80;
constexpr std::size_t kMaxCaseInspections = 40;
constexpr std::size_t kMaxCases = 50;

using ojson = nlohmann::ordered_json;

enum class FindingStatus { Open, Fixed, Accepted, FalsePositive };
const char* findingStatusId(FindingStatus s);  // "open", "fixed", "accepted", "false_positive"
std::optional<FindingStatus> findingStatusFromId(const std::string& id);
const std::vector<FindingStatus>& allFindingStatuses();

struct CaseReport {
  std::string id;       // "r1", "r2", ... unique in the case
  std::string addedAt;  // ISO 8601 UTC, empty when the clock was not plausible
  ojson report;         // the exported report, schema faina.report v1
  ScanView view() const;
  std::string startedAt() const;
  bool cancelled() const;
};

struct CaseFinding {
  std::string id;      // finding id, e.g. "telnet_open"
  std::string target;  // "192.0.2.10:23" as in the report
  FindingStatus status = FindingStatus::Open;
  std::string note;
  std::string updatedAt;
};

struct CaseNote {
  std::string at;
  std::string text;  // typed by the user, sanitized
};

// Result of a network tool saved in the case: "upnp", "privacy", "dns", "guest",
// "trust". `data` follows the tool's own part of the case schema.
struct CaseInspection {
  std::string tool;
  std::string at;
  ojson data;
};

struct Case {
  std::string id;  // 16 lowercase hex digits
  std::string title;
  std::string createdAt, updatedAt;
  bool revealValues = false;  // keep personal values in clear (#28); default: masked
  std::vector<CaseReport> reports;
  std::vector<CaseFinding> findings;  // only those the user gave a status or a note
  std::vector<CaseNote> notes;
  std::vector<CaseInspection> inspections;

  const CaseFinding* finding(const std::string& id, const std::string& target) const;
  FindingStatus statusOf(const std::string& id, const std::string& target) const;
  void setStatus(const std::string& id, const std::string& target, FindingStatus s, const std::string& at);
  // Adds a report; false (and unchanged) when the case is full or the report is not v1.
  bool addReport(const std::string& reportJson, const std::string& at);
  bool addNote(const std::string& text, const std::string& at);
  bool addInspection(const std::string& tool, ojson data, const std::string& at);
};

// The findings of the case for the status list: every finding of the latest report,
// then those with a status that the latest report no longer shows.
struct CaseFindingRow {
  std::string id, target, lesson;
  Severity severity = Severity::Info;
  Params params;
  FindingStatus status = FindingStatus::Open;
  bool inLatest = false;  // seen by the latest report
};
std::vector<CaseFindingRow> caseFindingRows(const Case& c);

// Personal values (#28). A masked value keeps no character of the original.
ojson maskValue(const std::string& value, bool reveal);
// Text to show for a stored value: the value, or "" with *masked = true.
std::string maskedText(const ojson& v, bool* masked, std::size_t* length = nullptr);

std::string caseToJson(const Case& c);

struct CaseLoad {
  std::optional<Case> value;
  Message error;          // error.case_* when value is empty
  int fromVersion = 0;    // schema version of the file (0: a bare report, migrated)
  bool migrated = false;  // fromVersion != kCaseSchemaVersion
};
// Errors: error.case_json, error.case_invalid{field}, error.case_newer{version},
// error.case_too_large. A bare report (faina.report v1, from 0.1's reports/
// folder) is migrated into a new case with that one report.
CaseLoad caseFromJson(const std::string& text);

// ISO 8601 UTC for `unixTime`, or "" when the clock is not plausible.
std::string caseTime(std::int64_t unixTime, bool plausible);
// 16 random hex digits from `random` (Platform::randomBytes).
std::string newCaseId(const std::function<bool(std::uint8_t*, std::size_t)>& random);
bool validCaseId(const std::string& id);
// User text (titles, notes): sanitized, trimmed, at most maxBytes.
std::string cleanUserText(const std::string& text, std::size_t maxBytes);

struct CaseSummary {
  std::string id, title, updatedAt;
  std::size_t reports = 0, open = 0;
  Recovered from = Recovered::Main;
  bool readable = true;
  Message error;  // when !readable
};

class CaseStore {
 public:
  explicit CaseStore(std::string dataDir);
  std::string dir() const;
  std::string pathOf(const std::string& id) const;
  // Every case file, most recently updated first; unreadable ones are listed with
  // their error so the user can delete them (nothing is rewritten).
  std::vector<CaseSummary> list() const;
  CaseLoad load(const std::string& id, Recovered* from = nullptr) const;
  // Atomic write. A migrated file is copied to <id>.json.v<N>.orig first.
  bool save(const Case& c, int migratedFrom = kCaseSchemaVersion);
  bool remove(const std::string& id);
  bool removeAll();
  std::size_t count() const;

  // 0.1 saved standalone reports in reports/: the ones that can be imported.
  std::vector<std::string> legacyReports() const;

  // Writes exports/case-<id>.json and .html; returns the paths written.
  std::vector<std::string> exportCase(const Case& c, const std::function<std::string(const std::string&, const Params&)>& tr) const;

 private:
  std::string dataDir_;
};

// Self-contained HTML (no scripts, no external resources). Every value from a report,
// the network or the user is escaped.
std::string caseToHtml(const Case& c, const std::function<std::string(const std::string&, const Params&)>& tr);
std::string htmlEscape(const std::string& s);

}  // namespace faina::app
