// SPDX-License-Identifier: GPL-3.0-or-later
// Case and report files are read back from the SD card, where anything can end up:
// case loading (with migration) and the report view used by comparisons (#29).
#include "faina/app/case_log.hpp"
#include "faina/compare.hpp"

extern "C" int LLVMFuzzerTestOneInput(const unsigned char* data, size_t size) {
  std::string text(reinterpret_cast<const char*>(data), size);
  auto l = faina::app::caseFromJson(text);
  if (l.value) {
    (void)faina::app::caseFindingRows(*l.value);
    (void)faina::app::caseToHtml(*l.value, [](const std::string& k, const faina::Params&) { return k; });
    if (l.value->reports.size() >= 2) {
      auto a = l.value->reports[0].view(), b = l.value->reports[1].view();
      (void)faina::scanDiffJson(a, b, faina::compareScans(a, b));
    }
  }
  if (auto v = faina::scanViewFromJson(text)) (void)faina::compareScans(*v, *v);
  return 0;
}
