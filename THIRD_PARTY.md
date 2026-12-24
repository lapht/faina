# Third-party components

Faina is GPL-3.0-or-later. It uses the components below, all under licenses compatible
with the GPL v3. Versions are pinned (with SHA-256) in `cmake/Dependencies.cmake`.

| Component | Version | License | Used for | Shipped in |
|---|---|---|---|---|
| [mbedTLS](https://github.com/Mbed-TLS/mbedtls) | 3.6.8 (PC and Switch, built from source) | Apache-2.0 | certificates, hashes, HTTPS client | CLI, `.nro` |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0 | MIT | JSON parsing and export | CLI, `.nro` |
| [GoogleTest](https://github.com/google/googletest) | 1.18.0 | BSD-3-Clause | unit tests | tests only |
| [NXHID](https://github.com/hyln9/nxhid) `usb_keyboard.c` | commit `6848084` (2026-10-24), adapted | MIT (`app/source/usb/LICENSE.nxhid`, `spikes/usb-keyboard/LICENSE.nxhid`) | USB keyboard over `usb:ds` | `.nro` (USB Studio, 0.3) and the USB spike test build (#16) |
| [libnx](https://github.com/switchbrew/libnx) | 4.12.0 (devkitPro image 20260219) | ISC | Switch runtime | `.nro` |
| devkitA64 / newlib | devkitPro image 20260219 | GPL with runtime exceptions / BSD-style | Switch toolchain and C library | `.nro` |
| [Sofia Sans](https://github.com/lettersoup/Sofia-Sans) | Regular, SemiBold, ExtraBold | SIL OFL 1.1 (`brand/fonts/OFL-SofiaSans.txt`) | interface font | `.nro` romfs, repository |
| [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) | Regular, Bold | SIL OFL 1.1 (`brand/fonts/OFL-JetBrainsMono.txt`) | addresses, ports, code | `.nro` romfs, repository |
| [Mozilla CA certificates](https://curl.se/docs/caextract.html) | `data/ca/cacert.json` (date and SHA-256; 2026-12-03 at the time of writing) | MPL 2.0 (notice inside `cacert.pem`) | certificate chain checks | `.nro` romfs (`ca/`), repository |
| [borealis](https://github.com/xfangfang/borealis) (xfangfang fork) | commit `8eb473b` (2026-12-10) | Apache-2.0 (`romfs licenses/borealis/`) | interface (app on PC and Switch) | `.nro`, PC app |
| bundled with borealis: [nanovg](https://github.com/memononen/nanovg), [fmt](https://github.com/fmtlib/fmt), [yoga](https://github.com/facebook/yoga), [tweeny](https://github.com/mobius3/tweeny), tinyxml2, stb_image, glad, libretro-common, [switch-libpulsar](https://github.com/p-sam/switch-libpulsar) | as in that commit | zlib, MIT, MIT, MIT, zlib, MIT/public domain, MIT, MIT, MIT | drawing, layout, text, XML, images, GL loader, sound | `.nro`, PC app |
| [GLFW](https://github.com/xfangfang/glfw) (xfangfang fork, PC); switch-glfw (Switch, portlibs) | commit `892256c`; 3.3.4 | zlib | window and input | PC app; `.nro` |
| switch-mesa, libdrm_nouveau (devkitPro portlibs) | 20.1.0, 1.0.1 | MIT | OpenGL on Switch | `.nro` |
| [Astro](https://astro.build), [Starlight](https://starlight.astro.build) | 7.5.3, 0.43.4 | MIT | website generator; their scripts and styles are in the built pages | website |
| [Pagefind](https://pagefind.app) | 1.6.0 | MIT | website search, runs in the visitor's browser from the site itself | website |
| starlight-links-validator, html-validate, [axe-core](https://github.com/dequelabs/axe-core), Playwright | 0.27.2, 11.30.0, 4.14.1, 1.66.1 | MIT, MIT, MPL-2.0, Apache-2.0 | website checks in CI | CI only |
| [Contributor Covenant](https://www.contributor-covenant.org) | 2.1 | CC BY 4.0 | `CODE_OF_CONDUCT.md` | repository |

## Licenses inside this repository

- Code, including `brand/source/` and `tools/`: GPL-3.0-or-later (`LICENSE`).
- Faina artwork in `brand/` (logo, mascot, icons, scenes, mock-ups, social preview):
  CC BY-SA 4.0 (`brand/LICENSE`). Attribution: "Faina contributors, CC BY-SA 4.0,
  https://github.com/lapht/faina". The `.nro` ships `brand/LICENSE` in its romfs next
  to the atlases and scenes.
- Fonts in `brand/fonts/`: SIL Open Font License 1.1, each with its `OFL-*.txt`, which
  also travels in the `.nro` romfs. The fonts are not covered by CC BY-SA or the GPL.

borealis' own `resources/font/` (Nintendo's and Morisawa's proprietary fonts) is deleted
when the source is downloaded and never reaches the repository, the romfs or a package
(`tools/check_fonts.py`, decision 0017). On the console, scripts that Sofia Sans does
not cover use the system's shared fonts, read at run time; on PC, a free system font.

Not used, on purpose: nmap data files and NSE scripts (NPSL). Signatures in
`data/signatures/` are written for Faina from RFCs, vendor documentation and test servers.

Faina is not affiliated with Nintendo. "Nintendo Switch" is a trademark of Nintendo.
