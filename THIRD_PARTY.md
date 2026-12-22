# Third-party components

Faina is GPL-3.0-or-later. It uses the components below, all under licenses compatible
with the GPL v3. Versions are pinned (with SHA-256) in `cmake/Dependencies.cmake`.

| Component | Version | License | Used for | Shipped in |
|---|---|---|---|---|
| [mbedTLS](https://github.com/Mbed-TLS/mbedtls) | 3.6.8 (PC and Switch, built from source) | Apache-2.0 | certificates, hashes, HTTPS client | CLI, `.nro` |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0 | MIT | JSON parsing and export | CLI, `.nro` |
| [GoogleTest](https://github.com/google/googletest) | 1.18.0 | BSD-3-Clause | unit tests | tests only |
| [libnx](https://github.com/switchbrew/libnx) | 4.12.0 (devkitPro image 20260219) | ISC | Switch runtime | `.nro` |
| devkitA64 / newlib | devkitPro image 20260219 | GPL with runtime exceptions / BSD-style | Switch toolchain and C library | `.nro` |
| [Sofia Sans](https://github.com/lettersoup/Sofia-Sans) | Regular, SemiBold, ExtraBold | SIL OFL 1.1 (`brand/fonts/OFL-SofiaSans.txt`) | interface font | `.nro` romfs, repository |
| [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) | Regular, Bold | SIL OFL 1.1 (`brand/fonts/OFL-JetBrainsMono.txt`) | addresses, ports, code | `.nro` romfs, repository |
| [Mozilla CA certificates](https://curl.se/docs/caextract.html) | `data/ca/cacert.json` (date and SHA-256; 2026-12-03 at the time of writing) | MPL 2.0 (notice inside `cacert.pem`) | certificate chain checks | `.nro` romfs (`ca/`), repository |
| [Contributor Covenant](https://www.contributor-covenant.org) | 2.1 | CC BY 4.0 | `CODE_OF_CONDUCT.md` | repository |

## Licenses inside this repository

- Code, including `brand/source/` and `tools/`: GPL-3.0-or-later (`LICENSE`).
- Faina artwork in `brand/` (logo, mascot, icons, scenes, mock-ups, social preview):
  CC BY-SA 4.0 (`brand/LICENSE`). Attribution: "Faina contributors, CC BY-SA 4.0,
  https://github.com/lapht/faina". The `.nro` ships `brand/LICENSE` in its romfs next
  to the atlases and scenes.
- Fonts in `brand/fonts/`: SIL Open Font License 1.1, each with its `OFL-*.txt`, which
  also travels in the `.nro` romfs. The fonts are not covered by CC BY-SA or the GPL.

The borealis UI library (`xfangfang/borealis`, Apache-2.0) is not used yet; its i18n
layout is followed so the app can adopt it.

Not used, on purpose: nmap data files and NSE scripts (NPSL). Signatures in
`data/signatures/` are written for Faina from RFCs, vendor documentation and test servers.

Faina is not affiliated with Nintendo. "Nintendo Switch" is a trademark of Nintendo.
