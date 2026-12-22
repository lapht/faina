// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/signatures.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

#include "faina/text.hpp"

#if __has_include(<filesystem>)
#include <filesystem>
namespace fs = std::filesystem;
#endif

namespace faina {

const char* probeId(Probe p) {
  switch (p) {
    case Probe::Banner: return "banner";
    case Probe::Http: return "http";
    case Probe::Tls: return "tls";
  }
  return "banner";
}

std::optional<Probe> probeFromId(std::string_view s) {
  if (s == "banner") return Probe::Banner;
  if (s == "http") return Probe::Http;
  if (s == "tls") return Probe::Tls;
  return std::nullopt;
}

const char* confidenceId(Confidence c) {
  switch (c) {
    case Confidence::Low: return "low";
    case Confidence::Medium: return "medium";
    case Confidence::High: return "high";
  }
  return "low";
}

// ---- line patterns -----------------------------------------------------------

namespace {

constexpr std::size_t kMaxCaptureLen = 64;
constexpr std::size_t kMaxMatchLines = 64;
constexpr std::size_t kMaxLineLen = 512;

struct Token {
  enum class Kind { Literal, Capture, Star } kind;
  std::string text;  // literal text or capture name
};

bool isVersionChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
         c == '+' || c == '~' || c == ':' || c == '-';
}
bool isWordChar(char c) { return static_cast<unsigned char>(c) > 0x20 && c != 0x7F; }

bool tokenize(std::string_view p, std::vector<Token>& out, std::string* why) {
  std::string lit;
  auto flush = [&] {
    if (!lit.empty()) out.push_back({Token::Kind::Literal, lit});
    lit.clear();
  };
  for (std::size_t i = 0; i < p.size(); ++i) {
    char c = p[i];
    if (c == '\\' && i + 1 < p.size()) {
      lit += p[++i];
    } else if (c == '*') {
      flush();
      out.push_back({Token::Kind::Star, {}});
    } else if (c == '{') {
      std::size_t close = p.find('}', i);
      if (close == std::string_view::npos) {
        if (why) *why = "unterminated capture";
        return false;
      }
      std::string name(p.substr(i + 1, close - i - 1));
      if (name.empty() || !std::all_of(name.begin(), name.end(), [](char ch) { return (ch >= 'a' && ch <= 'z') || ch == '_'; })) {
        if (why) *why = "capture names must be lowercase letters or '_'";
        return false;
      }
      flush();
      out.push_back({Token::Kind::Capture, name});
      i = close;
    } else {
      lit += c;
    }
  }
  flush();
  return true;
}

bool litAt(std::string_view s, std::size_t pos, std::string_view lit, bool icase) {
  if (pos + lit.size() > s.size()) return false;
  std::string_view sub = s.substr(pos, lit.size());
  return icase ? iequals(sub, lit) : sub == lit;
}

std::size_t findLit(std::string_view s, std::size_t from, std::string_view lit, bool icase) {
  for (std::size_t p = from; p + lit.size() <= s.size(); ++p)
    if (litAt(s, p, lit, icase)) return p;
  return std::string_view::npos;
}

}  // namespace

std::string validateLinePattern(std::string_view pattern) {
  std::vector<Token> toks;
  std::string why;
  if (pattern.empty()) return "empty pattern";
  if (pattern.size() > 200) return "pattern longer than 200 characters";
  if (!tokenize(pattern, toks, &why)) return why;
  int wild = 0;
  for (std::size_t i = 0; i < toks.size(); ++i) {
    if (toks[i].kind != Token::Kind::Literal) {
      ++wild;
      if (i + 1 < toks.size() && toks[i + 1].kind != Token::Kind::Literal)
        return "two wildcards/captures in a row are ambiguous";
    }
  }
  if (wild > 6) return "more than 6 wildcards/captures";
  if (toks.empty() || toks[0].kind != Token::Kind::Literal) return "a pattern must start with literal text";
  return {};
}

// Linear, non-backtracking: a capture or '*' ends at the first occurrence of
// the next literal; at the end of the pattern a capture takes the longest run
// of allowed characters and '*' accepts the rest of the line.
bool matchLinePattern(std::string_view pattern, std::string_view line, bool icase, Params* captures) {
  std::vector<Token> toks;
  if (!tokenize(pattern, toks, nullptr)) return false;
  if (line.size() > kMaxLineLen) line = line.substr(0, kMaxLineLen);
  Params caps;
  std::size_t pos = 0;
  for (std::size_t t = 0; t < toks.size(); ++t) {
    const Token& tok = toks[t];
    const Token* next = t + 1 < toks.size() ? &toks[t + 1] : nullptr;
    if (tok.kind == Token::Kind::Literal) {
      if (!litAt(line, pos, tok.text, icase)) return false;
      pos += tok.text.size();
    } else if (tok.kind == Token::Kind::Star) {
      if (!next) {
        pos = line.size();
      } else {
        std::size_t f = findLit(line, pos, next->text, icase);
        if (f == std::string_view::npos) return false;
        pos = f;
      }
    } else {
      bool version = tok.text == "version";
      std::size_t start = pos;
      while (pos < line.size() && pos - start < kMaxCaptureLen &&
             (version ? isVersionChar(line[pos]) : isWordChar(line[pos]))) {
        if (next && litAt(line, pos, next->text, icase)) break;
        ++pos;
      }
      if (pos == start) return false;
      caps.emplace_back(tok.text, std::string(line.substr(start, pos - start)));
    }
  }
  if (captures) *captures = std::move(caps);
  return true;
}

// ---- database ----------------------------------------------------------------

namespace {

bool parseHex(const std::string& s, std::vector<std::uint8_t>& out) {
  if (s.empty() || s.size() % 2 != 0 || s.size() > 64) return false;
  out.clear();
  for (std::size_t i = 0; i < s.size(); i += 2) {
    auto nib = [](char c) -> int {
      if (c >= '0' && c <= '9') return c - '0';
      if (c >= 'a' && c <= 'f') return c - 'a' + 10;
      if (c >= 'A' && c <= 'F') return c - 'A' + 10;
      return -1;
    };
    int hi = nib(s[i]), lo = nib(s[i + 1]);
    if (hi < 0 || lo < 0) return false;
    out.push_back(static_cast<std::uint8_t>(hi * 16 + lo));
  }
  return true;
}

bool validService(const std::string& s) {
  return !s.empty() && s.size() <= 32 &&
         std::all_of(s.begin(), s.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; });
}

using json = nlohmann::json;

std::string loadOne(const std::string& file, const std::string& text, std::vector<Signature>& sigs,
                    std::map<std::uint16_t, PortHint>& ports, std::set<std::string>& ids) {
  json j = json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return file + ": invalid JSON";
  if (!j.contains("schema_version") || j["schema_version"] != 1) return file + ": schema_version must be 1";
  for (auto it = j.begin(); it != j.end(); ++it)
    if (it.key() != "schema_version" && it.key() != "ports" && it.key() != "signatures" && it.key() != "comment")
      return file + ": unknown top-level key '" + it.key() + "'";

  if (j.contains("ports")) {
    if (!j["ports"].is_array()) return file + ": 'ports' must be an array";
    for (const auto& p : j["ports"]) {
      if (!p.is_object() || !p.contains("port") || !p["port"].is_number_unsigned() || !p.contains("service") ||
          !p["service"].is_string())
        return file + ": each port needs 'port' and 'service'";
      unsigned port = p["port"].get<unsigned>();
      if (port == 0 || port > 65535) return file + ": port out of range";
      PortHint h;
      h.port = static_cast<std::uint16_t>(port);
      h.service = p["service"].get<std::string>();
      if (!validService(h.service)) return file + ": invalid service name '" + h.service + "'";
      h.tls = p.value("tls", false);
      if (ports.count(h.port)) return file + ": duplicate port " + std::to_string(port);
      ports[h.port] = h;
    }
  }

  if (j.contains("signatures")) {
    if (!j["signatures"].is_array()) return file + ": 'signatures' must be an array";
    for (const auto& s : j["signatures"]) {
      if (!s.is_object()) return file + ": signature must be an object";
      static const std::set<std::string> allowed = {"id", "service", "product", "probe", "confidence", "match", "source", "comment"};
      for (auto it = s.begin(); it != s.end(); ++it)
        if (!allowed.count(it.key())) return file + ": unknown signature key '" + it.key() + "'";
      Signature sig;
      sig.id = s.value("id", "");
      std::string where = file + ": signature '" + sig.id + "'";
      if (sig.id.empty() || sig.id.size() > 64) return file + ": signature without a valid id";
      if (!ids.insert(sig.id).second) return where + ": duplicate id";
      sig.service = s.value("service", "");
      if (!validService(sig.service)) return where + ": invalid service";
      sig.product = s.value("product", "");
      auto probe = probeFromId(s.value("probe", ""));
      if (!probe) return where + ": probe must be banner, http or tls";
      sig.probe = *probe;
      std::string conf = s.value("confidence", "");
      if (conf == "high") sig.confidence = Confidence::High;
      else if (conf == "medium") sig.confidence = Confidence::Medium;
      else if (conf == "low") sig.confidence = Confidence::Low;
      else return where + ": confidence must be high, medium or low";
      sig.source = s.value("source", "");
      if (sig.source.size() < 4) return where + ": 'source' (RFC, documentation or test server) is required";
      if (!s.contains("match") || !s["match"].is_object() || s["match"].empty()) return where + ": 'match' object required";
      const json& m = s["match"];
      for (auto it = m.begin(); it != m.end(); ++it) {
        const std::string& k = it.key();
        const json& v = it.value();
        SignatureCondition c;
        if (k == "line" && v.is_string()) {
          c.kind = SignatureCondition::Kind::Line;
          c.text = v.get<std::string>();
          std::string why = validateLinePattern(c.text);
          if (!why.empty()) return where + ": bad line pattern: " + why;
        } else if (k == "contains" && v.is_string() && !v.get<std::string>().empty()) {
          c.kind = SignatureCondition::Kind::Contains;
          c.text = v.get<std::string>();
        } else if (k == "prefix_hex" && v.is_string()) {
          c.kind = SignatureCondition::Kind::PrefixHex;
          if (!parseHex(v.get<std::string>(), c.bytes)) return where + ": bad prefix_hex";
        } else if (k == "hex_at" && v.is_object() && v.contains("offset") && v["offset"].is_number_unsigned() &&
                   v.contains("hex") && v["hex"].is_string()) {
          c.kind = SignatureCondition::Kind::HexAt;
          c.offset = v["offset"].get<std::size_t>();
          if (c.offset > 1024 || !parseHex(v["hex"].get<std::string>(), c.bytes)) return where + ": bad hex_at";
        } else if (k == "icase" && v.is_boolean()) {
          sig.icase = v.get<bool>();
          continue;
        } else if (k == "version_at" && v.is_number_unsigned()) {
          sig.versionAt = v.get<std::size_t>();
          if (*sig.versionAt > 1024) return where + ": version_at too large";
          continue;
        } else {
          return where + ": bad match key '" + k + "'";
        }
        sig.conditions.push_back(std::move(c));
      }
      if (sig.conditions.empty()) return where + ": no match condition";
      sigs.push_back(std::move(sig));
    }
  }
  return {};
}

}  // namespace

Result<SignatureDb> SignatureDb::loadFromStrings(const std::vector<std::pair<std::string, std::string>>& files) {
  SignatureDb db;
  std::set<std::string> ids;
  for (const auto& f : files) {
    std::string err = loadOne(f.first, f.second, db.signatures_, db.ports_, ids);
    if (!err.empty()) return Result<SignatureDb>::fail("error.signatures_invalid", {{"detail", err}});
  }
  // Higher confidence first; stable keeps file order among equals.
  std::stable_sort(db.signatures_.begin(), db.signatures_.end(),
                   [](const Signature& a, const Signature& b) { return a.confidence > b.confidence; });
  return db;
}

Result<SignatureDb> SignatureDb::loadDirectory(const std::string& dir) {
  std::vector<std::pair<std::string, std::string>> files;
  std::error_code ec;
  std::vector<std::string> names;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    if (e.is_regular_file() && e.path().extension() == ".json") names.push_back(e.path().string());
  }
  if (ec) return Result<SignatureDb>::fail("error.signatures_missing", {{"path", dir}});
  std::sort(names.begin(), names.end());
  for (const auto& n : names) {
    std::ifstream in(n, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    files.emplace_back(fs::path(n).filename().string(), ss.str());
  }
  if (files.empty()) return Result<SignatureDb>::fail("error.signatures_missing", {{"path", dir}});
  return loadFromStrings(files);
}

const PortHint* SignatureDb::portHint(std::uint16_t port) const {
  auto it = ports_.find(port);
  return it == ports_.end() ? nullptr : &it->second;
}

namespace {

bool containsLit(std::string_view hay, std::string_view needle, bool icase) {
  return findLit(hay, 0, needle, icase) != std::string_view::npos;
}

}  // namespace

std::optional<SignatureMatch> SignatureDb::match(Probe probe, std::string_view data) const {
  if (data.empty()) return std::nullopt;
  if (data.size() > 64 * 1024) data = data.substr(0, 64 * 1024);
  auto lines = splitLines(data, kMaxMatchLines);
  for (const Signature& sig : signatures_) {
    if (sig.probe != probe) continue;
    SignatureMatch m;
    bool ok = true;
    for (const auto& c : sig.conditions) {
      switch (c.kind) {
        case SignatureCondition::Kind::PrefixHex:
          ok = data.size() >= c.bytes.size() && std::equal(c.bytes.begin(), c.bytes.end(), data.begin(),
                                                           [](std::uint8_t b, char ch) { return b == static_cast<std::uint8_t>(ch); });
          if (ok && m.evidence.empty()) m.evidence = std::string(data.substr(0, std::min<std::size_t>(data.size(), 32)));
          break;
        case SignatureCondition::Kind::HexAt:
          ok = data.size() >= c.offset + c.bytes.size() &&
               std::equal(c.bytes.begin(), c.bytes.end(), data.begin() + static_cast<std::ptrdiff_t>(c.offset),
                          [](std::uint8_t b, char ch) { return b == static_cast<std::uint8_t>(ch); });
          break;
        case SignatureCondition::Kind::Contains:
          ok = containsLit(data, c.text, sig.icase);
          break;
        case SignatureCondition::Kind::Line: {
          ok = false;
          for (auto line : lines) {
            Params caps;
            if (matchLinePattern(c.text, line, sig.icase, &caps)) {
              ok = true;
              m.evidence = std::string(line.substr(0, std::min<std::size_t>(line.size(), kMaxLineLen)));
              for (auto& kv : caps) {
                if (kv.first == "version") m.version = kv.second;
                m.captures.push_back(std::move(kv));
              }
              break;
            }
          }
          break;
        }
      }
      if (!ok) break;
    }
    if (!ok) continue;
    if (sig.versionAt && m.version.empty() && *sig.versionAt < data.size()) {
      std::size_t p = *sig.versionAt, s = p;
      while (p < data.size() && p - s < kMaxCaptureLen && isVersionChar(data[p])) ++p;
      m.version = std::string(data.substr(s, p - s));
    }
    if (m.evidence.empty()) m.evidence = std::string(data.substr(0, std::min<std::size_t>(data.size(), 128)));
    m.signature = &sig;
    return m;
  }
  return std::nullopt;
}

}  // namespace faina
