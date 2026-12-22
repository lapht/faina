// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Lessons are Markdown files (content/lessons/<locale>/<id>.md). The app shows a small
// subset: "# heading" (and deeper levels), paragraphs, "- " bullets, "1. " numbered
// items, "> " quotes, ``` fenced code blocks and pipe tables (| a | b |, header row
// and |---| separator). Inline **bold**, *italic* and `code` markers are removed,
// except inside code blocks, which keep their lines as written. See docs/TRANSLATING.md.

#include <string>
#include <vector>

namespace faina::app {

struct LessonBlock {
  enum class Kind { Heading, Paragraph, Bullet, Numbered, Quote, Code, Table } kind = Kind::Paragraph;
  std::string text;    // Code: the lines joined with '\n'; Table: empty
  int level = 0;       // Heading: number of '#' (the first "# " line is the title)
  std::string number;  // Numbered: "1.", "2."...
  std::vector<std::vector<std::string>> rows;  // Table: rows[0] is the header; cells already stripped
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
