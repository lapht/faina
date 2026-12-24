// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// USB Script Studio (0.3), the script language (#17): a small line-based language for
// typing text and key combinations, documented in docs/SCRIPTS.md. It also reads the
// common subset of existing .txt/.ducky scripts ("compatible with a subset of
// DuckyScript"; DuckyScript is a trademark of Hak5). The parser only produces typed
// events: no keyboard layout, no USB. Every problem is reported with its line, never
// skipped silently. Input is untrusted: hard limits on size, lines, expansion, time.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "faina/message.hpp"

namespace faina::script {

struct Limits {
  std::size_t maxBytes = 64 * 1024;       // file size
  std::size_t maxLineBytes = 2048;        // one line
  std::size_t maxLines = 2000;
  std::size_t maxEvents = 10000;          // after REPEAT expansion
  std::size_t maxTypedChars = 20000;      // characters of TYPE lines, after expansion
  unsigned maxWaitMs = 60000;             // one WAIT
  unsigned maxRepeat = 1000;              // one REPEAT
  unsigned maxKeyWaitMs = 1000;           // KEY_WAIT
  unsigned maxLineWaitMs = 10000;         // LINE_WAIT
  std::uint64_t maxTotalMs = 10ULL * 60 * 1000;  // estimated run time
  // Warnings (the script still runs after confirmation).
  unsigned warnWaitMs = 10000;
  unsigned warnRepeat = 50;
  std::size_t warnLines = 300;
  std::uint64_t warnTotalMs = 2ULL * 60 * 1000;
};

// Modifier bits as in the boot keyboard report (USB HID 1.11, appendix B).
enum Modifier : std::uint8_t {
  kCtrl = 0x01, kShift = 0x02, kAlt = 0x04, kGui = 0x08,
  kRightCtrl = 0x10, kRightShift = 0x20, kAltGr = 0x40, kRightGui = 0x80,
};

// A key in a PRESS combination: either a named key with a fixed position on every
// layout (Enter, F5, arrows; usage from the HID keyboard page) or a character, which
// the layout turns into a key later.
struct KeyRef {
  std::uint8_t usage = 0;   // named key; 0 if this is a character
  char32_t ch = 0;          // character key; 0 if named
  bool operator==(const KeyRef& o) const { return usage == o.usage && ch == o.ch; }
};

struct Event {
  enum class Kind { Text, Chord, Wait };
  Kind kind = Kind::Text;
  int line = 0;               // 1-based source line
  std::u32string text;        // Text: what to type
  std::uint8_t modifiers = 0; // Chord
  std::vector<KeyRef> keys;   // Chord: at most 6
  unsigned ms = 0;            // Wait
  unsigned keyWaitMs = 20;    // KEY_WAIT in force: pause after each press and release
};

struct Diagnostic {
  enum class Level { Error, Warning };
  Level level = Level::Error;
  int line = 0;    // 0: the whole script
  int column = 0;  // 1-based, 0 if not meaningful
  Message message; // script.diag.<id>, params always include "line"
};

struct Settings {
  unsigned keyWaitMs = 20;   // pause after each key press and release (KEY_WAIT)
  unsigned lineWaitMs = 0;   // pause after each command (LINE_WAIT, DEFAULT_DELAY); the
                             // parser adds it as a Wait event after each command
};

struct Stats {
  std::size_t lines = 0;       // source lines
  std::size_t commands = 0;    // lines that do something
  std::size_t events = 0;
  std::size_t typedChars = 0;
  std::uint64_t estimatedMs = 0;  // assumes one key per character; the engine is exact
};

struct Script {
  std::vector<Event> events;
  std::vector<Diagnostic> diagnostics;  // in line order
  Settings settings;                    // values before the first action (both may change later)
  Stats stats;
  bool compat = false;                  // used at least one compatibility command
  bool ok() const;                      // no errors
  std::size_t errorCount() const;
  std::size_t warningCount() const;
};

Script parse(std::string_view source, const Limits& limits = {});

// Named keys, for documentation, the editor's palette and tests.
struct NamedKey {
  const char* name;
  std::uint8_t usage;
};
const std::vector<NamedKey>& namedKeys();
// Usage of a named key (case-insensitive, with aliases); 0 if unknown.
std::uint8_t namedKeyUsage(std::string_view name);
// Modifier bit of a modifier name (CTRL, SHIFT, ALT, GUI, ALTGR and aliases); 0 if not one.
std::uint8_t modifierBit(std::string_view name);
// Canonical name of a named key usage ("ENTER"), "" if none.
std::string namedKeyName(std::uint8_t usage);

// Decodes UTF-8; false (and the 1-based byte column of the problem) on invalid input.
bool decodeUtf8(std::string_view s, std::u32string& out, int& badColumn);
std::string encodeUtf8(std::u32string_view s);

}  // namespace faina::script
