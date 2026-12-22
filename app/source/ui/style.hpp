// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Colours from brand/tokens.json (via faina_colors.h), fonts from brand/fonts, sizes
// from brand/BRAND.md (1280x720: title 40, heading 28-30, body 24, smallest 20).

#include <borealis.hpp>

#include <cstdint>
#include <string>

namespace faina::ui {

NVGcolor rgba(std::uint32_t rrggbbaa);
namespace col {
NVGcolor night();
NVGcolor surface();
NVGcolor raised();
NVGcolor line();
NVGcolor cream();
NVGcolor muted();
NVGcolor amber();
NVGcolor mint();
NVGcolor coral();
NVGcolor tone(const std::string& tone);  // "risk", "warning", "info", "ok"
}  // namespace col

namespace size {
constexpr float title = 40, heading = 30, subheading = 26, body = 24, small = 20;
constexpr float gutter = 40, rowGap = 10;
}  // namespace size

enum class Face { Regular, SemiBold, ExtraBold, Mono, MonoBold };
int fontId(Face f);

// Loads Sofia Sans (3 weights) and JetBrains Mono (2 weights) from the resources and
// gives every face the same fallbacks as borealis' regular font (console shared fonts
// for CJK on Switch) plus, on PC, a free system font for other scripts.
void loadFonts(const std::string& resourcesDir);

}  // namespace faina::ui
