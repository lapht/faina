# Faina brand guide

Faina is an open source app for learning network security on a Nintendo Switch running custom firmware.
*Faina* is Italian for beech marten, and slang for a sly person.

**Tagline:** Sniff. Learn. Defend. (keep it in English in every language)

## Logo

| File | Use |
|---|---|
| `logo/mark.svg` | Main mark, on dark backgrounds |
| `logo/mark-on-light.svg` | Light backgrounds |
| `logo/mark-mono-dark.svg`, `mark-mono-light.svg` | One colour: print, stickers, stamps |
| `logo/lockup.svg`, `lockup-on-light.svg` | Mark plus wordmark: README, site header |
| `logo/wordmark.svg` | Wordmark alone |
| `logo/icon-256.jpg` | `.nro` icon (256x256 baseline JPEG) |
| `logo/favicon-16.svg`, `favicon-16.png`, `favicon-32.png` | Redrawn on a 16 px grid. Use it below 24 px |
| `social/social-preview.png` | GitHub social preview, 1280x640 |

The snout is a keyhole. Keep clear space of one ear width around the mark. Do not tilt, outline or recolour it.
Write the name `Faina` in text; only the wordmark is lowercase.

## Colour

| Token | Hex | Use |
|---|---|---|
| night | `#12101C` | Background |
| surface | `#1D1930` | Rows, footer |
| raised | `#2A2540` | Active or highlighted areas |
| line | `#4B4470` | Progress tracks, dividers. Never text |
| cream | `#F4E9D8` | Main text, speech bubbles |
| muted | `#B3AAD0` | Secondary text |
| amber | `#FFB020` | Selection, accent, "review" severity |
| amberDeep | `#C9781A` | Accent on light backgrounds. Not for small text |
| mint | `#3DDC97` | OK |
| coral | `#FF5C5C` | At risk |

Cream, muted, amber, mint and coral all reach at least 4.5:1 on night, surface and raised.
Severity is never colour alone: always pair it with its icon and a word.
On a selected (amber) row, put severity inside a night-coloured chip.
Values are in `tokens.json`, `tokens/tokens.css` and `tokens/faina_colors.h`.

## Type

- **Sofia Sans** for interface text (400, 600, 800)
- **JetBrains Mono** for addresses, ports, headers and code (400, 700)

Both are under the SIL Open Font License; keep the `OFL-*.txt` files with them.
Both cover extended Latin, Cyrillic and Greek. For Vietnamese, Chinese, Japanese, Korean, Arabic and other scripts, fall back to a font that has them, such as the console's shared fonts where available.
On a 1280x720 screen: title 40, heading 28 to 30, body 24, smallest 20 px. Leave 30% spare width for translations.

## Mascot

Competent, sleepless, cynical. A marten whose throat patch is an open padlock.
Sprites are 64x64 (portrait) and side views, drawn at 1x. Scale by whole numbers with nearest-neighbour filtering, never smooth.

| Sprite | When | Sample line (EN) | Sample line (IT) |
|---|---|---|---|
| `idle` | Default | New network, old habits. | Rete nuova, vecchi vizi. |
| `smirk` | A finding worth a comment | A default password. How traditional. | Password di default. Un classico. |
| `happy` | Nothing wrong found | Nothing to say. It happens. | Niente da dire. Succede. |
| `scan` | Scan or test running | Quiet. I'm sniffing. | Silenzio. Sto annusando. |
| `alert` | Unexpected result | This was not on the map. | Questo non era sulla mappa. |
| `critical` | High risk | Open Telnet. In 2026. Brave. | Telnet aperto. Nel 2026. Coraggioso. |
| `study` | Lessons | I sit in the middle. I read it all. | Io sto nel mezzo. E leggo tutto. |
| `sleep` | Idle for a while | Wake me up if something burns. | Svegliami se brucia qualcosa. |
| `lost` | No network, no results | No network. No fun. | Niente rete, niente festa. |
| `error` | Faina itself failed | My fault, this time. | Stavolta è colpa mia. |

Side views: `run-0` to `run-5` (80 ms each), `stand-0/1`, `curl-0/1`. `mascot/atlas.png` with `atlas.json` holds them all.

**Voice:** one line, two at most. Joke about the configuration, never about the person. The joke never replaces the explanation.
Translators may rewrite a joke instead of translating it.

## Icons

16x16, two tones: main (`currentColor`) and accent (`--faina-accent`, amber by default). Show at 16, 32, 48, 64 or 96 px.
Hosts are prefixed `host-`. New icons: same grid, 1 px lines, one accent detail, no trademarks (that includes the Bluetooth rune).

## Not affiliated

No Nintendo or Flipper Devices logos, characters, button art or product shapes in Faina's artwork.
Say "for Nintendo Switch consoles running Atmosphère" only as a compatibility statement.

## Sources

`source/` rebuilds everything: `px.py` (palette and pixel tools), `mascot.py`, `body.py`, `icons.py`, `logo.py`, `scene.py`, `screens.html`. Run `all.sh`.
The screens are mock-ups with sample data.
