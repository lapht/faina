// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/text.hpp"

#include <cstdio>

namespace faina {

namespace {

void appendHexEscape(std::string& out, unsigned char c) {
  char buf[5];
  std::snprintf(buf, sizeof buf, "\\x%02x", c);
  out += buf;
}

void appendUnicodeEscape(std::string& out, unsigned cp) {
  char buf[11];
  std::snprintf(buf, sizeof buf, "\\u%04x", cp);
  out += buf;
}

bool isDangerousCodepoint(unsigned cp) {
  if (cp >= 0x80 && cp <= 0x9F) return true;      // C1 controls
  if (cp >= 0x202A && cp <= 0x202E) return true;  // bidi embeddings/overrides
  if (cp >= 0x2066 && cp <= 0x2069) return true;  // bidi isolates
  if (cp == 0x200E || cp == 0x200F || cp == 0x061C) return true;  // directional marks
  if (cp == 0xFEFF) return true;                  // BOM / zero-width no-break space
  if (cp >= 0xD800 && cp <= 0xDFFF) return true;  // surrogates (invalid in UTF-8)
  return false;
}

}  // namespace

std::string sanitizeForDisplay(std::string_view raw, std::size_t maxBytes) {
  std::string out;
  out.reserve(raw.size() < maxBytes ? raw.size() : maxBytes);
  std::size_t i = 0;
  while (i < raw.size()) {
    if (out.size() >= maxBytes) {
      out += "...";
      return out;
    }
    unsigned char c = static_cast<unsigned char>(raw[i]);
    if (c < 0x80) {
      if (c == '\n') out += "\\n";
      else if (c == '\r') out += "\\r";
      else if (c == '\t') out += "\\t";
      else if (c == '\\') out += "\\\\";
      else if (c < 0x20 || c == 0x7F) appendHexEscape(out, c);
      else out += static_cast<char>(c);
      ++i;
      continue;
    }
    // Decode one UTF-8 sequence strictly.
    std::size_t len = 0;
    unsigned cp = 0;
    if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; }
    bool valid = len != 0 && i + len <= raw.size();
    for (std::size_t k = 1; valid && k < len; ++k) {
      unsigned char cc = static_cast<unsigned char>(raw[i + k]);
      if ((cc & 0xC0) != 0x80) valid = false;
      else cp = (cp << 6) | (cc & 0x3F);
    }
    if (valid) {
      // Reject overlong encodings and out-of-range code points.
      if ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)))
        valid = false;
    }
    if (!valid) {
      appendHexEscape(out, c);
      ++i;
      continue;
    }
    if (isDangerousCodepoint(cp)) appendUnicodeEscape(out, cp);
    else out.append(raw.substr(i, len));
    i += len;
  }
  return out;
}

std::string toLowerAscii(std::string_view s) {
  std::string out(s);
  for (char& c : out)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return out;
}

std::string trim(std::string_view s) {
  std::size_t b = 0, e = s.size();
  while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
  while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
  return std::string(s.substr(b, e - b));
}

static char lowerc(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool startsWithIcase(std::string_view s, std::string_view prefix) {
  if (s.size() < prefix.size()) return false;
  for (std::size_t i = 0; i < prefix.size(); ++i)
    if (lowerc(s[i]) != lowerc(prefix[i])) return false;
  return true;
}

bool iequals(std::string_view a, std::string_view b) { return a.size() == b.size() && startsWithIcase(a, b); }

std::vector<std::string_view> splitLines(std::string_view s, std::size_t maxLines) {
  std::vector<std::string_view> out;
  std::size_t start = 0;
  while (start <= s.size() && out.size() < maxLines) {
    std::size_t nl = s.find('\n', start);
    std::size_t end = nl == std::string_view::npos ? s.size() : nl;
    std::string_view line = s.substr(start, end - start);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (nl == std::string_view::npos) {
      if (!line.empty()) out.push_back(line);
      break;
    }
    out.push_back(line);
    start = nl + 1;
  }
  return out;
}

bool parseUint(std::string_view s, unsigned long max, unsigned long& out) {
  if (s.empty() || s.size() > 10) return false;
  unsigned long v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    v = v * 10 + static_cast<unsigned long>(c - '0');
    if (v > max) return false;
  }
  out = v;
  return true;
}

}  // namespace faina
