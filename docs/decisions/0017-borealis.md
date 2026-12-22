# 0017 borealis for the interface

**Context.** The app needs one interface for Switch (controller and touch) and PC
(development, tests, screenshots), with translations.

**Decision.** `xfangfang/borealis`, Apache-2.0, pinned to commit
`8eb473b0fe179c4987152b6748ab4365968d9b10` (2026-12-10) by URL and SHA-256 in
`cmake/Borealis.cmake`; on PC its GLFW fork (`xfangfang/glfw`, zlib) is pinned the same
way. A prototype was built first: the same code compiles to a desktop program (GLFW +
OpenGL) and to the `.nro` (portlibs GLFW + Mesa), and every screen was opened on PC
(`tools/app_shots.py`, CI job "App (PC)").

- **Fonts.** borealis' `resources/font/switch_font.ttf` and `switch_icons.ttf` are
  proprietary (Nintendo, Morisawa). The download step deletes that folder, CMake stops
  if it is still there, and `tools/check_fonts.py` (CI) fails if any font that is not
  byte-identical to one in `brand/fonts/` appears in the repository, the romfs or the
  SD zip, or if a path contains those names. The app uses Sofia Sans and JetBrains Mono.
  On the console, scripts they do not cover come from the system's shared fonts
  (`plGetSharedFontByType`, loaded by borealis at run time); on PC from a free system
  font (DejaVu Sans or Noto Sans) if present. Button glyphs are drawn as key caps with a
  letter, so no icon font is needed.
- **Build.** borealis' own `toolchain.cmake` is not used: it puts the portlibs include
  folder (with mbedTLS 2.28 headers) first in the global flags. The portlibs include is
  added only to the borealis target; the engine keeps strict C++17, borealis gets GNU
  extensions (newlib hides `fileno`/`fdopen` otherwise).
- **Sockets.** borealis' `switch_wrapper.c` (`userAppInit`) initialises sockets, romfs and
  the services it needs: 12 BSD sessions as an application ("title takeover"), 2 from the
  album (applet mode). The app never initialises them again; scan concurrency is capped
  in applet mode (`app/logic/src/pace.cpp`).
- **Sound.** borealis plays the system's menu sounds through switch-libpulsar, read from
  the console at run time; nothing Nintendo-made is packaged.

**Consequences.** The `.nro` grows to about 10 MB (Mesa). Changing the language of
borealis' own hints needs a restart.
