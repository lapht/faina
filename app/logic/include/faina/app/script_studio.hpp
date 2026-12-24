// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// USB Script Studio (0.3) without UI: the script library (#22), the editable document
// with undo and autosave (#21) and the safety rules before a run (#23).
//
// Personal scripts live in <data>/scripts/ as .txt or .ducky files: copying a file
// there imports it, copying it out exports it. Built-in examples are read-only (romfs
// scripts/, listed in scripts.json) and can be duplicated into the personal folder.
// Every file is untrusted: size limits, names checked, never run on opening.

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "faina/message.hpp"
#include "faina/script.hpp"

namespace faina::app {

struct ScriptEntry {
  std::string id;        // built-in id, or the file name of a personal script
  std::string path;      // full path
  bool builtIn = false;
  // Built-in only: translated texts come from content/scripts/scripts.json.
  std::map<std::string, std::string> title, description;
  std::string layout;    // the layout the example is written for
  std::string lesson;    // linked lesson id
  std::string titleIn(const std::string& locale) const;
  std::string descriptionIn(const std::string& locale) const;
};

// content/scripts/scripts.json in the resources: [{id, file, layout, lesson, title{}, description{}}]
std::vector<ScriptEntry> builtInScripts(const std::string& resourcesDir);
// *.txt and *.ducky in <data>/scripts, sorted by name. Other files are ignored.
std::vector<ScriptEntry> personalScripts(const std::string& dataDir);
std::string scriptsDir(const std::string& dataDir);

// A file name a user may give a script: 1-48 characters of letters, digits, space,
// '-', '_', '.', ending in .txt or .ducky (".txt" is added when there is none). Empty if
// the name cannot be made valid.
std::string cleanScriptName(const std::string& wanted);
// "name.txt", "name (2).txt", ... the first that does not exist in <data>/scripts.
std::string uniqueScriptName(const std::string& dataDir, const std::string& wanted);

// Reads a script file with the parser's size limit. Errors: studio.error.<id>.
Result<std::string> readScript(const std::string& path, const script::Limits& limits = {});
// Atomic write into <data>/scripts/<name>; false on any failure.
bool saveScript(const std::string& dataDir, const std::string& name, const std::string& text);
bool deleteScript(const std::string& dataDir, const std::string& name);

// The editor's document: lines, undo and redo. Every change marks it dirty; the UI
// saves after each change (autosave) with saveScript, which survives a power loss.
class ScriptDoc {
 public:
  static constexpr std::size_t kUndoDepth = 100;
  ScriptDoc() = default;
  explicit ScriptDoc(const std::string& text);
  std::string text() const;  // lines joined with '\n', final newline
  const std::vector<std::string>& lines() const { return lines_; }
  std::size_t size() const { return lines_.size(); }

  // All return false (and change nothing) if the index is out of range or a limit
  // would be passed (script::Limits maxLines / maxLineBytes).
  bool insert(std::size_t at, const std::string& line);  // at == size() appends
  bool replace(std::size_t i, const std::string& line);
  bool duplicate(std::size_t i);
  bool remove(std::size_t i);
  bool moveUp(std::size_t i);
  bool moveDown(std::size_t i);
  bool undo();
  bool redo();
  bool canUndo() const { return !undo_.empty(); }
  bool canRedo() const { return !redo_.empty(); }
  bool dirty() const { return dirty_; }
  void markSaved() { dirty_ = false; }
  // Lines containing `needle` (case-insensitive ASCII), from `from` on, wrapping.
  std::optional<std::size_t> find(const std::string& needle, std::size_t from) const;

 private:
  void snapshot();
  bool lineOk(const std::string& l) const;
  std::vector<std::string> lines_;
  std::vector<std::vector<std::string>> undo_, redo_;
  bool dirty_ = false;
  script::Limits limits_;
};

// Kind of a line for colours in the editor: comment, text, key, wait, setting, repeat,
// unknown (the parser decides what is an error).
std::string lineKind(const std::string& line);

// Safety (#23). Safe Lab: built-in lesson scripts within these limits run after a
// preview; everything else is a custom script with the explanation the first time and
// static checks. Both always need the confirmation of each run.
struct SafeLabLimits {
  std::size_t maxLines = 40;
  std::uint64_t maxDurationMs = 60000;
};
bool isSafeLab(const ScriptEntry& entry, const script::Script& parsed, const SafeLabLimits& lim = {});

}  // namespace faina::app
