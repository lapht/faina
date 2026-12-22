// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/style.hpp"

#include <unistd.h>

#include <vector>

#include "faina_colors.h"

namespace faina::ui {

NVGcolor rgba(std::uint32_t v) {
  return nvgRGBA(static_cast<unsigned char>(v >> 24), static_cast<unsigned char>(v >> 16), static_cast<unsigned char>(v >> 8),
                 static_cast<unsigned char>(v));
}

namespace col {
NVGcolor night() { return rgba(faina::color::night); }
NVGcolor surface() { return rgba(faina::color::surface); }
NVGcolor raised() { return rgba(faina::color::raised); }
NVGcolor line() { return rgba(faina::color::line); }
NVGcolor cream() { return rgba(faina::color::cream); }
NVGcolor muted() { return rgba(faina::color::muted); }
NVGcolor amber() { return rgba(faina::color::amber); }
NVGcolor mint() { return rgba(faina::color::mint); }
NVGcolor coral() { return rgba(faina::color::coral); }
NVGcolor tone(const std::string& t) {
  if (t == "risk") return coral();
  if (t == "warning") return amber();
  if (t == "ok") return mint();
  return muted();
}
}  // namespace col

namespace {
int g_fonts[5] = {-1, -1, -1, -1, -1};

int loadFace(const std::string& name, const std::string& path) {
  if (::access(path.c_str(), F_OK) != 0) return -1;
  if (!brls::Application::loadFontFromFile(name, path)) return -1;
  return brls::Application::getFont(name);
}
}  // namespace

int fontId(Face f) {
  int id = g_fonts[static_cast<int>(f)];
  return id >= 0 ? id : brls::Application::getDefaultFont();
}

void loadFonts(const std::string& res) {
  NVGcontext* vg = brls::Application::getNVGContext();
  const std::string dir = res + "brand/fonts/";
  g_fonts[0] = brls::Application::getFont(brls::FONT_REGULAR);  // SofiaSans-Regular via USER_FONT_PATH
  g_fonts[1] = loadFace("faina-semibold", dir + "SofiaSans-SemiBold.ttf");
  g_fonts[2] = loadFace("faina-extrabold", dir + "SofiaSans-ExtraBold.ttf");
  g_fonts[3] = loadFace("faina-mono", dir + "JetBrainsMono-Regular.ttf");
  g_fonts[4] = loadFace("faina-mono-bold", dir + "JetBrainsMono-Bold.ttf");

  std::vector<int> fallbacks;
  for (const std::string& n : {brls::FONT_CHINESE_SIMPLIFIED, brls::FONT_CHINESE_SIMPLIFIED_EXT,
                               brls::FONT_CHINESE_TRADITIONAL, brls::FONT_KOREAN_REGULAR})
    if (int id = brls::Application::getFont(n); id >= 0) fallbacks.push_back(id);
#ifndef __SWITCH__
  // A free font for scripts Sofia Sans does not cover (Vietnamese, Arabic, ...).
  for (const char* p : {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
                        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", "/Library/Fonts/Arial Unicode.ttf"}) {
    int id = loadFace("faina-fallback", p);
    if (id >= 0) {
      fallbacks.push_back(id);
      nvgAddFallbackFontId(vg, g_fonts[0], id);
      break;
    }
  }
#endif
  for (int i = 1; i < 5; ++i) {
    if (g_fonts[i] < 0) continue;
    if (g_fonts[0] >= 0) nvgAddFallbackFontId(vg, g_fonts[i], g_fonts[0]);
    for (int fb : fallbacks) nvgAddFallbackFontId(vg, g_fonts[i], fb);
  }
}

}  // namespace faina::ui
