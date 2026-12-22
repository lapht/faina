// SPDX-License-Identifier: GPL-3.0-or-later
// Matches arbitrary replies against the repository signatures, and fuzzes
// the pattern matcher itself (pattern and line both attacker-influenced).
#include <memory>
#include <string>

#include "faina/signatures.hpp"

extern "C" int LLVMFuzzerTestOneInput(const unsigned char* data, size_t size) {
  static std::unique_ptr<faina::SignatureDb> db = [] {
    auto r = faina::SignatureDb::loadDirectory(std::string(FAINA_SOURCE_DIR) + "/data/signatures");
    if (!r) __builtin_trap();
    return std::make_unique<faina::SignatureDb>(std::move(r).value());
  }();
  std::string_view s(reinterpret_cast<const char*>(data), size);
  (void)db->match(faina::Probe::Banner, s);
  (void)db->match(faina::Probe::Http, s);
  auto nl = s.find('\n');
  if (nl != std::string_view::npos) {
    std::string_view pattern = s.substr(0, nl), line = s.substr(nl + 1);
    if (faina::validateLinePattern(pattern).empty()) {
      faina::Params caps;
      (void)faina::matchLinePattern(pattern, line, size % 2 == 0, &caps);
    }
  }
  return 0;
}
