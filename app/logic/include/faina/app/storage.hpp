// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Files under the app's data folder (sdmc:/switch/faina/ on Switch). Writes never
// leave a half-written file in place if the console loses power:
//   1. write <file>.tmp and flush it to the card (fsync)
//   2. rename <file> to <file>.bak
//   3. rename <file>.tmp to <file>, then delete <file>.bak
// Readers take the first of <file>, <file>.bak, <file>.tmp that parses.
// (The Switch file system refuses to rename onto an existing name, hence step 2.)

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace faina::app {

// mkdir -p. True if the directory exists afterwards.
bool ensureDir(const std::string& dir);

std::optional<std::string> readFile(const std::string& path, std::size_t maxBytes = 4u << 20);

// Atomic replace as described above; creates the parent directory.
bool writeFileAtomic(const std::string& path, const std::string& data);

// Appends a line and forces it to the card before returning (diagnostics log).
bool appendLineSynced(const std::string& path, const std::string& line);

enum class Recovered { Main, Backup, Temp, None };
const char* recoveredId(Recovered r);  // "main", "backup", "temp", "none"

// Returns the content of the first valid candidate (see above), or nullopt.
std::optional<std::string> readWithRecovery(const std::string& path, const std::function<bool(const std::string&)>& valid,
                                            Recovered* from = nullptr);

// Removes a file and its .tmp/.bak siblings. Missing files are fine.
void removeWithSiblings(const std::string& path);
// Removes a directory tree (only regular files and directories). True if gone.
bool removeTree(const std::string& dir);

// Names of the regular files in a directory (no ".", ".." or subfolders), sorted.
std::vector<std::string> listFiles(const std::string& dir);

std::string joinPath(const std::string& a, const std::string& b);

}  // namespace faina::app
