// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/storage.hpp"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <algorithm>
#include <cstdio>

namespace faina::app {

std::string joinPath(const std::string& a, const std::string& b) {
  if (a.empty()) return b;
  if (a.back() == '/') return a + b;
  return a + "/" + b;
}

namespace {

bool isDir(const std::string& p) {
  struct stat st {};
  return ::stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool exists(const std::string& p) {
  struct stat st {};
  return ::stat(p.c_str(), &st) == 0;
}

std::string parentOf(const std::string& p) {
  auto slash = p.find_last_of('/');
  if (slash == std::string::npos) return {};
  if (slash > 0 && p[slash - 1] == ':') return p.substr(0, slash + 1);  // "sdmc:/x" -> "sdmc:/"
  return p.substr(0, slash);
}

bool writeSynced(const std::string& path, const std::string& data, const char* mode) {
  std::FILE* f = std::fopen(path.c_str(), mode);
  if (!f) return false;
  bool ok = data.empty() || std::fwrite(data.data(), 1, data.size(), f) == data.size();
  ok = std::fflush(f) == 0 && ok;
  ok = ::fsync(fileno(f)) == 0 && ok;
  ok = std::fclose(f) == 0 && ok;
  return ok;
}

}  // namespace

bool ensureDir(const std::string& dir) {
  if (dir.empty() || isDir(dir)) return true;
  std::string parent = parentOf(dir);
  if (!parent.empty() && parent != dir && !ensureDir(parent)) return false;
  if (::mkdir(dir.c_str(), 0755) != 0 && errno != EEXIST) return false;
  return isDir(dir);
}

std::optional<std::string> readFile(const std::string& path, std::size_t maxBytes) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return std::nullopt;
  std::string out;
  char buf[8192];
  std::size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
    out.append(buf, n);
    if (out.size() > maxBytes) {
      std::fclose(f);
      return std::nullopt;
    }
  }
  bool err = std::ferror(f) != 0;
  std::fclose(f);
  if (err) return std::nullopt;
  return out;
}

bool writeFileAtomic(const std::string& path, const std::string& data) {
  std::string parent = parentOf(path);
  if (!parent.empty() && !ensureDir(parent)) return false;
  const std::string tmp = path + ".tmp", bak = path + ".bak";
  if (!writeSynced(tmp, data, "wb")) {
    std::remove(tmp.c_str());
    return false;
  }
  std::remove(bak.c_str());
  if (exists(path) && std::rename(path.c_str(), bak.c_str()) != 0) return false;
  if (std::rename(tmp.c_str(), path.c_str()) != 0) {
    std::rename(bak.c_str(), path.c_str());  // put the old file back
    return false;
  }
  std::remove(bak.c_str());
  return true;
}

bool appendLineSynced(const std::string& path, const std::string& line) {
  std::string parent = parentOf(path);
  if (!parent.empty() && !ensureDir(parent)) return false;
  return writeSynced(path, line + "\n", "ab");
}

const char* recoveredId(Recovered r) {
  switch (r) {
    case Recovered::Main:
      return "main";
    case Recovered::Backup:
      return "backup";
    case Recovered::Temp:
      return "temp";
    case Recovered::None:
      break;
  }
  return "none";
}

std::optional<std::string> readWithRecovery(const std::string& path, const std::function<bool(const std::string&)>& valid,
                                            Recovered* from) {
  const std::pair<std::string, Recovered> candidates[] = {
      {path, Recovered::Main}, {path + ".bak", Recovered::Backup}, {path + ".tmp", Recovered::Temp}};
  for (const auto& c : candidates) {
    auto text = readFile(c.first);
    if (text && valid(*text)) {
      if (from) *from = c.second;
      return text;
    }
  }
  if (from) *from = Recovered::None;
  return std::nullopt;
}

void removeWithSiblings(const std::string& path) {
  std::remove(path.c_str());
  std::remove((path + ".tmp").c_str());
  std::remove((path + ".bak").c_str());
}

bool removeTree(const std::string& dir) {
  if (!isDir(dir)) return !exists(dir) || std::remove(dir.c_str()) == 0;
  if (DIR* d = ::opendir(dir.c_str())) {
    while (dirent* e = ::readdir(d)) {
      std::string name = e->d_name;
      if (name == "." || name == "..") continue;
      std::string p = joinPath(dir, name);
      if (isDir(p)) removeTree(p);
      else std::remove(p.c_str());
    }
    ::closedir(d);
  }
  return ::rmdir(dir.c_str()) == 0 || !exists(dir);
}

std::vector<std::string> listFiles(const std::string& dir) {
  std::vector<std::string> out;
  if (DIR* d = ::opendir(dir.c_str())) {
    while (dirent* e = ::readdir(d)) {
      std::string name = e->d_name;
      if (name == "." || name == "..") continue;
      struct stat st {};
      if (::stat(joinPath(dir, name).c_str(), &st) == 0 && S_ISREG(st.st_mode)) out.push_back(name);
    }
    ::closedir(d);
  }
  std::sort(out.begin(), out.end());
  return out;
}

}  // namespace faina::app
