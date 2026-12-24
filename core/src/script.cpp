// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/script.hpp"

#include <algorithm>
#include <array>

#include "faina/text.hpp"

namespace faina::script {

namespace {

const std::vector<NamedKey> kNamedKeys = {
    {"ENTER", 0x28}, {"ESC", 0x29}, {"BACKSPACE", 0x2A}, {"TAB", 0x2B}, {"SPACE", 0x2C},
    {"CAPSLOCK", 0x39}, {"F1", 0x3A}, {"F2", 0x3B}, {"F3", 0x3C}, {"F4", 0x3D}, {"F5", 0x3E},
    {"F6", 0x3F}, {"F7", 0x40}, {"F8", 0x41}, {"F9", 0x42}, {"F10", 0x43}, {"F11", 0x44},
    {"F12", 0x45}, {"PRINTSCREEN", 0x46}, {"SCROLLLOCK", 0x47}, {"PAUSE", 0x48},
    {"INSERT", 0x49}, {"HOME", 0x4A}, {"PAGEUP", 0x4B}, {"DELETE", 0x4C}, {"END", 0x4D},
    {"PAGEDOWN", 0x4E}, {"RIGHT", 0x4F}, {"LEFT", 0x50}, {"DOWN", 0x51}, {"UP", 0x52},
    {"NUMLOCK", 0x53}, {"MENU", 0x65},
};

struct Alias {
  const char* alias;
  const char* name;
};
const Alias kKeyAliases[] = {
    {"RETURN", "ENTER"}, {"ESCAPE", "ESC"}, {"DEL", "DELETE"}, {"UPARROW", "UP"},
    {"DOWNARROW", "DOWN"}, {"LEFTARROW", "LEFT"}, {"RIGHTARROW", "RIGHT"}, {"APP", "MENU"},
    {"PAGE_UP", "PAGEUP"}, {"PAGE_DOWN", "PAGEDOWN"}, {"BREAK", "PAUSE"}, {"PRINT", "PRINTSCREEN"},
};

struct ModName {
  const char* name;
  std::uint8_t bit;
};
const ModName kModifiers[] = {
    {"CTRL", kCtrl},  {"CONTROL", kCtrl}, {"SHIFT", kShift}, {"ALT", kAlt},     {"OPTION", kAlt},
    {"GUI", kGui},    {"WINDOWS", kGui},  {"COMMAND", kGui}, {"CMD", kGui},     {"META", kGui},
    {"SUPER", kGui},  {"ALTGR", kAltGr},  {"RIGHT_ALT", kAltGr},
};

// Commands of other script formats that Faina recognises but does not run: reported
// as "not supported", not as "unknown".
const char* const kUnsupported[] = {
    "IF", "ELSE", "END_IF", "WHILE", "END_WHILE", "VAR", "DEFINE", "FUNCTION", "END_FUNCTION",
    "RETURN", "ATTACKMODE", "EXFIL", "HOLD", "RELEASE", "STRING_BLOCK", "END_STRING",
    "STRINGLN_BLOCK", "END_STRINGLN", "REM_BLOCK", "END_REM", "WAIT_FOR_BUTTON_PRESS",
    "BUTTON_DEF", "END_BUTTON", "DISABLE_BUTTON", "ENABLE_BUTTON", "LED_OFF", "LED_R", "LED_G",
    "HIDE_PAYLOAD", "RESTORE_PAYLOAD", "SAVE_HOST_KEYBOARD_LOCK_STATE",
    "RESTORE_HOST_KEYBOARD_LOCK_STATE", "WAIT_FOR_CAPS_ON", "WAIT_FOR_CAPS_OFF",
    "WAIT_FOR_CAPS_CHANGE", "WAIT_FOR_NUM_ON", "WAIT_FOR_NUM_OFF", "WAIT_FOR_NUM_CHANGE",
    "WAIT_FOR_SCROLL_ON", "WAIT_FOR_SCROLL_OFF", "WAIT_FOR_SCROLL_CHANGE", "RANDOM_LOWERCASE_LETTER",
    "RANDOM_UPPERCASE_LETTER", "RANDOM_LETTER", "RANDOM_NUMBER", "RANDOM_SPECIAL", "RANDOM_CHAR",
    "VID", "PID", "MAN", "PROD", "SERIAL", "STOP_PAYLOAD", "RESET", "JITTER", "INJECT_MOD",
    "INJECT_VAR", "DELAY_RANDOM", "STRING_DELAY", "STRINGDELAY", "REPLAY",
};

std::string upper(std::string_view s) {
  std::string out(s);
  for (auto& c : out)
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  return out;
}

Message diag(const char* id, int line, Params extra = {}) {
  Params p{{"line", std::to_string(line)}};
  for (auto& kv : extra) p.push_back(std::move(kv));
  return Message{std::string("script.diag.") + id, std::move(p)};
}

// One printable character as it may appear in a parameter: control characters escaped.
std::string shown(std::string_view s) { return sanitizeForDisplay(s, 64); }

struct Parser {
  explicit Parser(const Limits& l) : lim(l) {}
  const Limits& lim;
  Script out;
  std::uint64_t ms = 0;              // estimated time so far
  Settings cur;                      // settings while parsing
  bool anyAction = false;
  bool limitHit = false;
  int lastCommandLine = 0;
  std::vector<Event> lastEvents;     // events of the previous command, for REPEAT
  bool lastRepeatable = false;
  int lastWaitLine = 0;              // line of a WAIT with no action after it

  void error(int line, int col, Message m) {
    out.diagnostics.push_back({Diagnostic::Level::Error, line, col, std::move(m)});
  }
  void warning(int line, int col, Message m) {
    out.diagnostics.push_back({Diagnostic::Level::Warning, line, col, std::move(m)});
  }

  std::uint64_t cost(const Event& e) const {
    switch (e.kind) {
      case Event::Kind::Text: return static_cast<std::uint64_t>(e.text.size()) * 2 * cur.keyWaitMs;
      case Event::Kind::Chord: return 2ULL * cur.keyWaitMs;
      case Event::Kind::Wait: return e.ms;
    }
    return 0;
  }

  // Adds the events of one command (or one repetition). False once a hard limit is hit.
  bool emit(int line, const std::vector<Event>& evs) {
    for (const auto& e : evs) {
      if (out.events.size() >= lim.maxEvents) {
        error(line, 0, diag("too_many_events", line, {{"max", std::to_string(lim.maxEvents)}}));
        limitHit = true;
        return false;
      }
      if (e.kind == Event::Kind::Text) {
        out.stats.typedChars += e.text.size();
        if (out.stats.typedChars > lim.maxTypedChars) {
          error(line, 0, diag("too_much_text", line, {{"max", std::to_string(lim.maxTypedChars)}}));
          limitHit = true;
          return false;
        }
      }
      ms += cost(e);
      Event copy = e;
      copy.line = line;
      copy.keyWaitMs = cur.keyWaitMs;
      out.events.push_back(std::move(copy));
    }
    if (cur.lineWaitMs) {
      if (out.events.size() >= lim.maxEvents) {
        error(line, 0, diag("too_many_events", line, {{"max", std::to_string(lim.maxEvents)}}));
        limitHit = true;
        return false;
      }
      Event w;
      w.kind = Event::Kind::Wait;
      w.ms = cur.lineWaitMs;
      w.line = line;
      w.keyWaitMs = cur.keyWaitMs;
      out.events.push_back(w);
      ms += cur.lineWaitMs;
    }
    if (ms > lim.maxTotalMs) {
      error(line, 0, diag("too_long", line, {{"max_s", std::to_string(lim.maxTotalMs / 1000)}}));
      limitHit = true;
      return false;
    }
    return true;
  }

  bool number(std::string_view arg, unsigned max, unsigned& v) {
    unsigned long n = 0;
    if (!parseUint(trim(arg), 0xFFFFFFFFUL, n)) return false;
    v = n > max ? max + 1 : static_cast<unsigned>(n);
    return true;
  }

  // "CTRL+ALT+T", "CTRL ALT t", "GUI r", "ENTER". Returns false with an error added.
  bool chord(int line, std::string_view spec, Event& e) {
    e.kind = Event::Kind::Chord;
    std::vector<std::string> parts;
    std::string word;
    for (char c : spec) {
      if (c == ' ' || c == '\t' || (c == '+' && !word.empty())) {
        if (!word.empty()) parts.push_back(word);
        word.clear();
      } else {
        word.push_back(c);
      }
    }
    if (!word.empty()) parts.push_back(word);
    if (parts.empty()) {
      error(line, 0, diag("press_empty", line));
      return false;
    }
    for (const auto& p : parts) {
      if (auto bit = modifierBit(p)) {
        e.modifiers |= bit;
        continue;
      }
      KeyRef k;
      if (auto u = namedKeyUsage(p)) {
        k.usage = u;
      } else {
        std::u32string cps;
        int bad = 0;
        if (!decodeUtf8(p, cps, bad) || cps.size() != 1 || cps[0] < 0x20 || cps[0] == 0x7F) {
          error(line, 0, diag("unknown_key", line, {{"key", shown(p)}}));
          return false;
        }
        char32_t ch = cps[0];
        if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';  // GUI R means the R key, not Shift+R
        k.ch = ch;
      }
      if (std::find(e.keys.begin(), e.keys.end(), k) != e.keys.end()) continue;
      if (e.keys.size() == 6) {
        error(line, 0, diag("too_many_keys", line));
        return false;
      }
      e.keys.push_back(k);
    }
    if (e.keys.empty() && !e.modifiers) {
      error(line, 0, diag("press_empty", line));
      return false;
    }
    return true;
  }

  void command(int line, std::string_view raw) {
    std::string_view s = raw;
    // Leading whitespace is allowed (indentation); a TYPE argument keeps its own spaces.
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    if (s.empty()) return;
    if (s.front() == '#' || s.substr(0, 2) == "//") return;
    auto sp = s.find_first_of(" \t");
    std::string kw = upper(s.substr(0, sp));
    std::string_view arg = sp == std::string_view::npos ? std::string_view() : s.substr(sp + 1);
    if (kw == "REM") {
      out.compat = true;
      return;
    }

    std::vector<Event> evs;
    auto action = [&](Event e) { evs.push_back(std::move(e)); };

    if (kw == "TYPE" || kw == "TYPELN" || kw == "STRING" || kw == "STRINGLN") {
      if (kw == "STRING" || kw == "STRINGLN") out.compat = true;
      Event e;
      e.kind = Event::Kind::Text;
      int bad = 0;
      if (!decodeUtf8(arg, e.text, bad)) {
        error(line, static_cast<int>(sp + 1) + bad, diag("bad_utf8", line));
        return;
      }
      for (std::size_t i = 0; i < e.text.size(); ++i) {
        char32_t c = e.text[i];
        if ((c < 0x20 && c != '\t') || c == 0x7F || (c >= 0x80 && c < 0xA0) || c == 0xFEFF ||
            (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069)) {
          error(line, 0, diag("control_char", line, {{"code", "U+" + [&] {
                                 char b[8];
                                 std::snprintf(b, sizeof(b), "%04X", static_cast<unsigned>(c));
                                 return std::string(b);
                               }()}}));
          return;
        }
      }
      if (e.text.empty() && (kw == "TYPE" || kw == "STRING")) {
        warning(line, 0, diag("type_empty", line));
        return;
      }
      if (!e.text.empty()) action(e);
      if (kw == "TYPELN" || kw == "STRINGLN") {
        Event enter;
        enter.kind = Event::Kind::Chord;
        enter.keys.push_back({0x28, 0});
        action(enter);
      }
    } else if (kw == "PRESS") {
      Event e;
      if (!chord(line, arg, e)) return;
      action(e);
    } else if (kw == "WAIT" || kw == "DELAY") {
      if (kw == "DELAY") out.compat = true;
      unsigned v = 0;
      if (!number(arg, lim.maxWaitMs, v)) {
        error(line, 0, diag("bad_number", line, {{"value", shown(trim(arg))}}));
        return;
      }
      if (v > lim.maxWaitMs) {
        error(line, 0, diag("wait_too_long", line, {{"max", std::to_string(lim.maxWaitMs)}}));
        return;
      }
      if (v == 0) warning(line, 0, diag("wait_zero", line));
      else if (v > lim.warnWaitMs) warning(line, 0, diag("wait_long", line, {{"s", std::to_string(v / 1000)}}));
      Event e;
      e.kind = Event::Kind::Wait;
      e.ms = v;
      action(e);
    } else if (kw == "KEY_WAIT" || kw == "LINE_WAIT" || kw == "DEFAULT_DELAY" || kw == "DEFAULTDELAY") {
      bool key = kw == "KEY_WAIT";
      if (!key && kw != "LINE_WAIT") out.compat = true;
      unsigned max = key ? lim.maxKeyWaitMs : lim.maxLineWaitMs;
      unsigned v = 0;
      if (!number(arg, max, v)) {
        error(line, 0, diag("bad_number", line, {{"value", shown(trim(arg))}}));
        return;
      }
      if (v > max) {
        error(line, 0, diag("setting_too_high", line, {{"command", kw}, {"max", std::to_string(max)}}));
        return;
      }
      if (key && v < 5) {
        error(line, 0, diag("key_wait_too_low", line));
        return;
      }
      (key ? cur.keyWaitMs : cur.lineWaitMs) = v;
      if (!anyAction) out.settings = cur;
      lastRepeatable = false;
      return;
    } else if (kw == "REPEAT") {
      unsigned n = 0;
      if (!number(arg, lim.maxRepeat, n) || n == 0) {
        error(line, 0, diag("bad_number", line, {{"value", shown(trim(arg))}}));
        return;
      }
      if (n > lim.maxRepeat) {
        error(line, 0, diag("repeat_too_high", line, {{"max", std::to_string(lim.maxRepeat)}}));
        return;
      }
      if (!lastRepeatable) {
        error(line, 0, diag("repeat_nothing", line));
        return;
      }
      if (n > lim.warnRepeat) warning(line, 0, diag("repeat_high", line, {{"count", std::to_string(n)}}));
      out.stats.commands++;
      for (unsigned i = 0; i < n && !limitHit; ++i) emit(line, lastEvents);
      return;  // REPEAT REPEAT repeats the same command again
    } else if (std::find_if(std::begin(kUnsupported), std::end(kUnsupported),
                            [&](const char* u) { return kw == u; }) != std::end(kUnsupported)) {
      error(line, 1, diag("unsupported", line, {{"command", shown(kw)}}));
      return;
    } else {
      // A bare key line from other formats: "ENTER", "CTRL ALT t", "GUI r".
      std::string first = kw;
      if (modifierBit(first) || namedKeyUsage(first)) {
        out.compat = true;
        Event e;
        if (!chord(line, s, e)) return;
        action(e);
      } else {
        error(line, 1, diag("unknown_command", line, {{"command", shown(s.substr(0, sp))}}));
        return;
      }
    }
    if (evs.empty()) return;
    bool isWaitOnly = evs.size() == 1 && evs[0].kind == Event::Kind::Wait;
    if (!isWaitOnly) {
      anyAction = true;
      lastWaitLine = 0;
    } else {
      lastWaitLine = line;
    }
    out.stats.commands++;
    lastCommandLine = line;
    lastEvents = evs;
    lastRepeatable = true;
    emit(line, evs);
  }

  void run(std::string_view src) {
    if (src.size() > lim.maxBytes) {
      error(0, 0, diag("file_too_big", 0, {{"max_kib", std::to_string(lim.maxBytes / 1024)}}));
      return;
    }
    if (src.substr(0, 3) == "\xEF\xBB\xBF") src.remove_prefix(3);
    if (src.find('\0') != std::string_view::npos) {
      error(0, 0, diag("binary", 0));
      return;
    }
    std::size_t pos = 0;
    int line = 0;
    while (pos <= src.size() && !limitHit) {
      auto nl = src.find('\n', pos);
      std::string_view l = src.substr(pos, nl == std::string_view::npos ? std::string_view::npos : nl - pos);
      if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
      ++line;
      if (static_cast<std::size_t>(line) > lim.maxLines) {
        error(line, 0, diag("too_many_lines", line, {{"max", std::to_string(lim.maxLines)}}));
        break;
      }
      if (l.size() > lim.maxLineBytes) {
        error(line, 0, diag("line_too_long", line, {{"max", std::to_string(lim.maxLineBytes)}}));
      } else {
        command(line, l);
      }
      if (nl == std::string_view::npos || nl + 1 == src.size()) break;  // a final newline ends the last line
      pos = nl + 1;
    }
    out.stats.lines = static_cast<std::size_t>(line);
    if (!out.events.empty() && !anyAction)
      warning(0, 0, diag("nothing_typed", 0));
    if (lastWaitLine && anyAction)
      warning(lastWaitLine, 0, diag("wait_at_end", lastWaitLine));
    if (out.events.empty() && out.errorCount() == 0) warning(0, 0, diag("empty", 0));
    if (out.stats.lines > lim.warnLines)
      warning(0, 0, diag("many_lines", 0, {{"count", std::to_string(out.stats.lines)}}));
    if (ms > lim.warnTotalMs && !limitHit)
      warning(0, 0, diag("long_run", 0, {{"s", std::to_string(ms / 1000)}}));
    out.stats.events = out.events.size();
    out.stats.estimatedMs = ms;
    std::stable_sort(out.diagnostics.begin(), out.diagnostics.end(),
                     [](const Diagnostic& a, const Diagnostic& b) { return a.line < b.line; });
  }
};

}  // namespace

bool Script::ok() const { return errorCount() == 0; }
std::size_t Script::errorCount() const {
  return static_cast<std::size_t>(std::count_if(diagnostics.begin(), diagnostics.end(),
                                                [](const Diagnostic& d) { return d.level == Diagnostic::Level::Error; }));
}
std::size_t Script::warningCount() const { return diagnostics.size() - errorCount(); }

Script parse(std::string_view source, const Limits& limits) {
  Parser p(limits);
  p.run(source);
  if (!p.out.ok()) p.out.events.clear();  // nothing of a script with errors can run
  return std::move(p.out);
}

const std::vector<NamedKey>& namedKeys() { return kNamedKeys; }

std::uint8_t namedKeyUsage(std::string_view name) {
  std::string u = upper(name);
  for (const auto& a : kKeyAliases)
    if (u == a.alias) u = a.name;
  for (const auto& k : kNamedKeys)
    if (u == k.name) return k.usage;
  return 0;
}

std::uint8_t modifierBit(std::string_view name) {
  std::string u = upper(name);
  for (const auto& m : kModifiers)
    if (u == m.name) return m.bit;
  return 0;
}

std::string namedKeyName(std::uint8_t usage) {
  for (const auto& k : kNamedKeys)
    if (k.usage == usage) return k.name;
  return "";
}

bool decodeUtf8(std::string_view s, std::u32string& out, int& badColumn) {
  out.clear();
  for (std::size_t i = 0; i < s.size();) {
    auto b = static_cast<unsigned char>(s[i]);
    char32_t cp = 0;
    int n = 0;
    if (b < 0x80) { cp = b; n = 0; }
    else if ((b & 0xE0) == 0xC0) { cp = b & 0x1F; n = 1; }
    else if ((b & 0xF0) == 0xE0) { cp = b & 0x0F; n = 2; }
    else if ((b & 0xF8) == 0xF0) { cp = b & 0x07; n = 3; }
    else { badColumn = static_cast<int>(i) + 1; return false; }
    for (int k = 1; k <= n; ++k) {
      if (i + static_cast<std::size_t>(k) >= s.size()) { badColumn = static_cast<int>(i) + 1; return false; }
      auto c = static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]);
      if ((c & 0xC0) != 0x80) { badColumn = static_cast<int>(i) + 1; return false; }
      cp = (cp << 6) | (c & 0x3F);
    }
    static const char32_t kMin[] = {0, 0x80, 0x800, 0x10000};
    if (cp < kMin[n] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
      badColumn = static_cast<int>(i) + 1;
      return false;
    }
    out.push_back(cp);
    i += static_cast<std::size_t>(n) + 1;
  }
  return true;
}

std::string encodeUtf8(std::u32string_view s) {
  std::string out;
  for (char32_t c : s) {
    if (c < 0x80) {
      out.push_back(static_cast<char>(c));
    } else if (c < 0x800) {
      out.push_back(static_cast<char>(0xC0 | (c >> 6)));
      out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    } else if (c < 0x10000) {
      out.push_back(static_cast<char>(0xE0 | (c >> 12)));
      out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    } else {
      out.push_back(static_cast<char>(0xF0 | (c >> 18)));
      out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    }
  }
  return out;
}

}  // namespace faina::script
