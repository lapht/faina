// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/lesson.hpp"

#include <sstream>

#include "faina/app/storage.hpp"

namespace faina::app {

namespace {
std::string trim(const std::string& s) {
  auto b = s.find_first_not_of(" \t\r");
  if (b == std::string::npos) return {};
  auto e = s.find_last_not_of(" \t\r");
  return s.substr(b, e - b + 1);
}

std::string rtrim(const std::string& s) {
  auto e = s.find_last_not_of(" \t\r");
  return e == std::string::npos ? std::string() : s.substr(0, e + 1);
}

// "| a | b |" -> {"a", "b"}. Outer pipes are optional.
std::vector<std::string> tableCells(const std::string& t) {
  std::string s = t;
  if (!s.empty() && s.front() == '|') s.erase(0, 1);
  if (!s.empty() && s.back() == '|') s.pop_back();
  std::vector<std::string> cells;
  std::size_t start = 0;
  while (true) {
    auto bar = s.find('|', start);
    cells.push_back(stripInline(trim(s.substr(start, bar == std::string::npos ? std::string::npos : bar - start))));
    if (bar == std::string::npos) break;
    start = bar + 1;
  }
  return cells;
}

// |---|:--:| and the like.
bool isTableSeparator(const std::string& t) {
  if (t.empty() || t.find('-') == std::string::npos) return false;
  for (char c : t)
    if (c != '|' && c != '-' && c != ':' && c != ' ') return false;
  return true;
}

// "12. text" -> number "12.", text "text".
bool numberedItem(const std::string& t, std::string& number, std::string& text) {
  std::size_t i = 0;
  while (i < t.size() && i < 3 && t[i] >= '0' && t[i] <= '9') ++i;
  if (i == 0 || i + 1 >= t.size() || t[i] != '.' || t[i + 1] != ' ') return false;
  number = t.substr(0, i + 1);
  text = trim(t.substr(i + 2));
  return true;
}
}  // namespace

std::string stripInline(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (c == '`') continue;
    // '*' and '_' used as emphasis markers: drop a run of them when it touches a word.
    if (c == '*') continue;
    out.push_back(c);
  }
  return out;
}

Lesson parseLesson(const std::string& id, const std::string& markdown) {
  Lesson l;
  l.id = id;
  std::istringstream in(markdown);
  std::string line, para;
  std::size_t words = 0;
  auto flush = [&]() {
    if (!para.empty()) {
      LessonBlock b;
      b.text = stripInline(para);
      l.blocks.push_back(std::move(b));
    }
    para.clear();
  };
  constexpr std::size_t kNone = static_cast<std::size_t>(-1);
  auto add = [&](LessonBlock::Kind k, std::string text) {
    LessonBlock b;
    b.kind = k;
    b.text = std::move(text);
    l.blocks.push_back(std::move(b));
    return l.blocks.size() - 1;
  };
  std::size_t code = kNone;   // index of the open fenced block
  std::size_t table = kNone;  // index of the table being read
  bool codeEmpty = true;      // no line in the open code block yet
  while (std::getline(in, line)) {
    std::string t = trim(line);
    {
      std::istringstream w(t);
      std::string word;
      while (w >> word) ++words;
    }
    if (code != kNone) {
      if (t.rfind("```", 0) == 0) {
        code = kNone;
      } else {
        if (!codeEmpty) l.blocks[code].text += "\n";
        l.blocks[code].text += rtrim(line);
        codeEmpty = false;
      }
      continue;
    }
    if (table != kNone && (t.empty() || t[0] != '|')) table = kNone;
    if (t.empty()) {
      flush();
    } else if (t.rfind("```", 0) == 0) {
      flush();
      code = add(LessonBlock::Kind::Code, "");
      codeEmpty = true;
    } else if (t[0] == '|') {
      flush();
      if (isTableSeparator(t)) continue;
      if (table == kNone) table = add(LessonBlock::Kind::Table, "");
      l.blocks[table].rows.push_back(tableCells(t));
    } else if (t[0] == '#') {
      flush();
      auto hashes = t.find_first_not_of('#');
      std::string h = hashes == std::string::npos ? std::string() : trim(t.substr(hashes));
      if (l.title.empty() && t.rfind("# ", 0) == 0) {
        l.title = stripInline(h);
      } else {
        auto i = add(LessonBlock::Kind::Heading, stripInline(h));
        l.blocks[i].level = static_cast<int>(hashes == std::string::npos ? t.size() : hashes);
      }
    } else if (t.rfind("- ", 0) == 0 || t.rfind("* ", 0) == 0) {
      flush();
      add(LessonBlock::Kind::Bullet, stripInline(trim(t.substr(2))));
    } else if (std::string number, text; numberedItem(t, number, text)) {
      flush();
      l.blocks[add(LessonBlock::Kind::Numbered, stripInline(text))].number = number;
    } else if (t[0] == '>') {
      flush();
      add(LessonBlock::Kind::Quote, stripInline(trim(t.substr(1))));
    } else {
      para += (para.empty() ? "" : " ") + t;
    }
  }
  flush();
  l.minutes = static_cast<int>((words + 179) / 180);
  if (l.minutes < 1) l.minutes = 1;
  return l;
}

const std::vector<std::string>& lessonOrder() {
  static const std::vector<std::string> order = {
      "subnets",          "local-discovery",       "port-scanning",       "service-identification",
      "exposed-services", "cleartext-protocols",   "version-disclosure",  "https-redirect",
      "http-security-headers", "tls-versions",     "certificates",        "encoding-and-hashing",
      "jwt",              "upnp-port-mapping", "what-devices-reveal", "dns-split-horizon",
      "guest-network-isolation", "usb-keyboards"};
  return order;
}

Lesson loadLesson(const std::string& lessonsDir, const std::string& locale, const std::string& id) {
  for (const std::string& l : {locale, std::string("en-US")}) {
    if (auto text = readFile(joinPath(joinPath(lessonsDir, l), id + ".md"), 256 * 1024)) {
      Lesson lesson = parseLesson(id, *text);
      lesson.locale = l;
      return lesson;
    }
  }
  Lesson none;
  none.id = id;
  return none;
}

}  // namespace faina::app
