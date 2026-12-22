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
    if (!para.empty()) l.blocks.push_back({LessonBlock::Kind::Paragraph, stripInline(para)});
    para.clear();
  };
  while (std::getline(in, line)) {
    std::string t = trim(line);
    {
      std::istringstream w(t);
      std::string word;
      while (w >> word) ++words;
    }
    if (t.empty()) {
      flush();
    } else if (t[0] == '#') {
      flush();
      std::string h = trim(t.substr(t.find_first_not_of('#')));
      if (l.title.empty() && t.rfind("# ", 0) == 0) l.title = stripInline(h);
      else l.blocks.push_back({LessonBlock::Kind::Heading, stripInline(h)});
    } else if (t.rfind("- ", 0) == 0 || t.rfind("* ", 0) == 0) {
      flush();
      l.blocks.push_back({LessonBlock::Kind::Bullet, stripInline(trim(t.substr(2)))});
    } else if (t[0] == '>') {
      flush();
      l.blocks.push_back({LessonBlock::Kind::Quote, stripInline(trim(t.substr(1)))});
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
      "jwt"};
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
