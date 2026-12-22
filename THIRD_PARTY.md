# Third-party components

Faina is GPL-3.0-or-later. It uses the components below, all under licenses compatible
with the GPL v3. Versions are pinned (with SHA-256) in `cmake/Dependencies.cmake`.

| Component | Version | License | Used for | Shipped in |
|---|---|---|---|---|
| [mbedTLS](https://github.com/Mbed-TLS/mbedtls) | 3.6.8 (PC), 2.28.10 (Switch, devkitPro portlibs) | Apache-2.0 | certificates, hashes, HTTPS client | CLI, `.nro` |
| [nlohmann/json](https://github.com/nlohmann/json) | 3.12.0 | MIT | JSON parsing and export | CLI, `.nro` |
| [GoogleTest](https://github.com/google/googletest) | 1.18.0 | BSD-3-Clause | unit tests | tests only |
| [libnx](https://github.com/switchbrew/libnx) | 4.12.0 (devkitPro image 20260219) | ISC | Switch runtime | `.nro` |
| devkitA64 / newlib | devkitPro image 20260219 | GPL with runtime exceptions / BSD-style | Switch toolchain and C library | `.nro` |
| [Contributor Covenant](https://www.contributor-covenant.org) | 2.1 | CC BY 4.0 | `CODE_OF_CONDUCT.md` | repository |

The borealis UI library (`xfangfang/borealis`, Apache-2.0) is not used yet; its i18n
layout is followed so the app can adopt it.

Not used, on purpose: nmap data files and NSE scripts (NPSL). Signatures in
`data/signatures/` are written for Faina from RFCs, vendor documentation and test servers.

Faina is not affiliated with Nintendo. "Nintendo Switch" is a trademark of Nintendo.
