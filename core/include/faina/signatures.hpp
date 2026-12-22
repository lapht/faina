// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Service signatures written for Faina (data/signatures/*.json).
// Format and matching rules: docs/SIGNATURES.md.

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "faina/message.hpp"

namespace faina {

enum class Probe { Banner, Http, Tls };
const char* probeId(Probe p);
std::optional<Probe> probeFromId(std::string_view s);

enum class Confidence { Low, Medium, High };
const char* confidenceId(Confidence c);

struct SignatureCondition {
  enum class Kind { Line, Contains, PrefixHex, HexAt } kind = Kind::Line;
  std::string text;                 // pattern (Line) or literal (Contains)
  std::vector<std::uint8_t> bytes;  // PrefixHex / HexAt
  std::size_t offset = 0;           // HexAt
};

struct Signature {
  std::string id;
  std::string service;  // "ssh", "http", "ftp" ... (technical, not translated)
  std::string product;  // "OpenSSH" (optional)
  Probe probe = Probe::Banner;
  Confidence confidence = Confidence::Medium;
  bool icase = false;
  std::vector<SignatureCondition> conditions;  // all must match
  std::optional<std::size_t> versionAt;        // extract a version run at this raw offset
  std::string source;                          // provenance: RFC, docs, test server
};

struct PortHint {
  std::uint16_t port = 0;
  std::string service;
  bool tls = false;
};

struct SignatureMatch {
  const Signature* signature = nullptr;
  std::string version;  // raw capture, sanitized by the caller before display
  Params captures;
  std::string evidence;  // the line or bytes that matched (raw, bounded)
};

// Pattern matcher for "line" conditions, exposed for tests.
// Literal text, "{name}" captures and "*" wildcards; anchored at the start.
bool matchLinePattern(std::string_view pattern, std::string_view line, bool icase, Params* captures);
// Validates a pattern; returns an empty string or a developer-facing reason.
std::string validateLinePattern(std::string_view pattern);

class SignatureDb {
 public:
  // Loads every *.json file in `dir`. Errors are developer-facing (English):
  // signature files are maintained by contributors, not end users.
  static Result<SignatureDb> loadDirectory(const std::string& dir);
  static Result<SignatureDb> loadFromStrings(const std::vector<std::pair<std::string, std::string>>& files);

  std::optional<SignatureMatch> match(Probe probe, std::string_view data) const;
  const PortHint* portHint(std::uint16_t port) const;
  const std::vector<Signature>& signatures() const { return signatures_; }
  const std::map<std::uint16_t, PortHint>& ports() const { return ports_; }

 private:
  std::vector<Signature> signatures_;
  std::map<std::uint16_t, PortHint> ports_;
};

}  // namespace faina
