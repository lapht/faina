# 0022 Website

**Context.** #14: a site in English and Italian on GitHub Pages, with the lessons the
app uses, a download page that follows the releases, no trackers or third-party fonts.

**Decision.**
- **Astro 7 + Starlight 0.43** in `site/` (checked 2026-12-22: Starlight releases every
  few weeks, 0.43.4 on 2026-12-21). It covers what we need out of the box: multilingual
  docs with English fallback and a notice on untranslated pages, local search
  (Pagefind, no external service), keyboard navigation. A hand-written generator would
  have had to rebuild all of that. Versions are exact in `package.json` and locked.
- **Lessons** are not copied into `site/`: `scripts/prepare.mjs` reads
  `content/lessons/<locale>/` at every build, takes the title from the first heading
  and the order from `lessonOrder()` in `app/logic/src/lesson.cpp`, and writes the
  pages Starlight needs into git-ignored folders. Lesson files stay as the app reads
  them. A note about building `faina-cli` is added on the site only.
- **Download page**: the build reads the newest release (pre-releases included) and its
  `SHA256SUMS` from the GitHub API; visitors' browsers call nothing. A published release
  starts the site workflow again on `main` (a tag cannot deploy to `github-pages`).
- **Console versions**: `site/src/data/console-tests.json` is the only place to change
  after a console test; the installation page in both languages reads it.
- **Translation status**: `tools/check_i18n.py --json`, the same script CI runs.
- **Brand**: fonts, logo, mascot and icons are copied byte for byte from `brand/` into
  `public/brand/` at build time (C2PA kept, nothing recompressed). Dark theme only, as
  in the brand guide; colours mapped from `brand/tokens.json`.
- **Screenshots**: six per language from `tools/app_shots.py` (PC build, test data on
  loopback), committed under `site/public/screenshots/`, captioned as PC screenshots.
- **Checks on every pull request** (`.github/workflows/site.yml`, job "Site"): build
  with internal link validation (starlight-links-validator, fails on broken links),
  html-validate, and axe-core WCAG 2.1 A/AA at phone and desktop width, plus "no
  horizontal scroll" and "no request to another host". External links:
  `site-links.yml`, weekly and by hand, never blocking.
- `npm audit` reports moderate advisories in `css-what` via `svgo` (Astro's SVG
  optimiser), used only at build time on our own files; accepted until Astro updates.
