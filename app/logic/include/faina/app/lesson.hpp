// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Lessons are Markdown files (content/lessons/<locale>/<id>.md). The app shows a small
// subset: "# heading", paragraphs, "- " bullets, "> " quotes; inline **bold**, *italic*
// and `code` markers are removed. See docs/TRANSLATING.md.

#include <string>
#include <vector>

namespace faina::app {

struct LessonBlock {
  enum class Kind { Heading, Paragraph, Bullet, Quote } kind = Kind::Paragraph;
  std::string text;
};

struct Lesson {
  std::string id;
  std::string locale;  // the locale the text was found in (fallback: en-US)
  std::string title;
  std::vector<LessonBlock> blocks;
  int minutes = 1;  // reading time, about 180 words a minute
};

Lesson parseLesson(const std::string& id, const std::string& markdown);
std::string stripInline(const std::string& text);

// The 13 lessons in teaching order. A test checks it matches content/lessons/en-US.
const std::vector<std::string>& lessonOrder();

// Loads <dir>/<locale>/<id>.md, falling back to en-US. Empty title if not found.
Lesson loadLesson(const std::string& lessonsDir, const std::string& locale, const std::string& id);

}  // namespace faina::app
