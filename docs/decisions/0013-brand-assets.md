# 0013 Brand assets in the repository and in the .nro

**Context.** The visual identity was approved as a ready-made `brand/` folder (images,
fonts, tokens, mock-ups and the scripts that produced them). It replaces the neutral
placeholders used until then.

**Decision.**
- `brand/` holds the approved files unchanged, byte for byte, Content Credentials (C2PA)
  included. Changes go through `brand/source/` and a reviewed pull request; the scripts
  write only into an empty folder outside `brand/`, and `compare.py` checks a rebuild
  (pixels for rasters, SVG text without the C2PA manifest).
- Licenses: artwork CC BY-SA 4.0 (`brand/LICENSE`, the official legal code text), fonts
  SIL OFL 1.1 (their `OFL-*.txt` next to them), scripts GPL-3.0-or-later like all code.
- The `.nro` icon is `brand/logo/icon-256.jpg`. The romfs gets, under `brand/`, only what
  the app will draw: mascot and icon atlases (PNG + JSON), scenes, fonts with their OFL
  texts, and the CC BY-SA license. SVGs are left out: they use `currentColor` and a CSS
  variable that native renderers usually ignore. Files are copied from `brand/` by
  CMake, never by hand; editing them re-runs the configure step.
- `brand/tokens.json` is the colour source. `tools/check_tokens.py` (CI and ctest) fails
  if `tokens/tokens.css` or `tokens/faina_colors.h` disagree. The old placeholder
  `tokens.json` had a different structure; nothing in the code read it.
- CI extracts the icon and romfs from the built `.nro` (`tools/nro_assets.py`, formats
  from switchbrew.org) and compares them with `brand/`.
- The README shows two mock-ups from `brand/screens/en/` (home, host) captioned "Design
  mock-up, sample data". The default-password sample line in `BRAND.md` is not used in
  the app or the README: Faina tests no credentials.

**Consequences.** The `.nro` grows by about 0.8 MB (mostly fonts). The GitHub social
preview cannot be set through the public REST or GraphQL API, so it is uploaded by hand.
