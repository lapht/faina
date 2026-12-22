# Faina brand

The approved visual identity: logo, mascot, icons, scenes, fonts, colours, social preview
and screen mock-ups. Read [`BRAND.md`](BRAND.md) before using or adding artwork.

## Licenses

| What | License | File |
|---|---|---|
| Artwork: everything in `brand/` except the two items below | CC BY-SA 4.0 | [`LICENSE`](LICENSE) |
| Fonts in `fonts/` (Sofia Sans, JetBrains Mono) | SIL Open Font License 1.1 | `fonts/OFL-*.txt` |
| Scripts in `source/` | GPL-3.0-or-later, like the rest of the code | [`../LICENSE`](../LICENSE) |

Attribution for the artwork: "Faina contributors, CC BY-SA 4.0, https://github.com/lapht/faina".
The images carry Content Credentials (C2PA) metadata: keep it, do not strip it.

## Layout

| Folder | Contents |
|---|---|
| `logo/` | mark, lockups, wordmark, `.nro` icon (`icon-256.jpg`), favicons |
| `mascot/` | sprites (`png/`, `svg/`), `atlas.png` + `atlas.json`, animations |
| `icons/` | 16x16 icons (`png/`, `svg/`), `atlas.png` + `atlas.json` |
| `scenes/` | night rooftop backgrounds |
| `fonts/` | TTF files and their OFL licenses |
| `tokens.json`, `tokens/` | colours, type sizes, spacing; CSS and C++ versions |
| `screens/` | design mock-ups with sample data, not screenshots of the app |
| `social/` | GitHub social preview, 1280x640 |
| `source/` | scripts that rebuild all of the above ([`source/README.md`](source/README.md)) |

`tokens.json` is the source of the colours. `tools/check_tokens.py` (run in CI) checks
that `tokens/tokens.css` and `tokens/faina_colors.h` carry the same values.

The `.nro` uses `logo/icon-256.jpg` as its icon. Its romfs gets, at build time, the two
atlases, the scenes, the fonts with their licenses and `LICENSE`, under `romfs:/brand/`.
In the app use the PNG atlases, not the SVG files: the SVGs rely on `currentColor` and a
CSS variable, which native renderers usually ignore. Scale pixel art by whole numbers
with nearest-neighbour filtering.
