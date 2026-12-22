# Changelog

All notable changes are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and versions follow
[Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.1.0-alpha.1] - 2026-12-22

First alpha, for testing on a console (`docs/CONSOLE_TEST.md`). Builds for Switch and
tested on PC; not yet verified on hardware.

### Added
- Network engine (`core/`): non-blocking TCP engine with pacing and cancellation;
  host discovery (ICMP, TCP, mDNS, SSDP); TCP connect port scan with a quick profile;
  service identification with Faina's own signatures, evidence and confidence;
  HTTP checks (security headers, HTTPS redirect, exposed information, cookies);
  TLS checks (versions via a hand-built ClientHello, certificate expiry, name, chain,
  key and signature strength, clock plausibility); offline toolbox (hashes, Base64, hex,
  URL encoding, JWT decoding, subnet calculator); versioned JSON report.
- `faina-cli` for PC, in English and Italian.
- Translations in the borealis layout with a checker for CI; 13 lessons in English and Italian.
- Minimal Switch `.nro` that links the engine and shows its version (builds in CI;
  not yet tested on a console).
- Visual identity in `brand/`: logo, mascot sprites and atlas, icons, scenes, fonts
  (Sofia Sans, JetBrains Mono), colour tokens, social preview and screen mock-ups, with
  the scripts that rebuild them. Artwork under CC BY-SA 4.0, fonts under the OFL.
- The `.nro` uses the Faina icon and carries the atlases, scenes and fonts in its romfs.
- CI checks that the colour files match `brand/tokens.json` and that the built `.nro`
  contains the icon and the brand assets.
- CI on Linux, sanitizers, fuzzing, `.nro` build; macOS build and tests started by hand
  before releases; release workflow for `v*` tags.

- Mozilla's CA list (curl extract, pinned by date and SHA-256) in the `.nro` romfs, so
  the console can check certificate chains; `tools/update_ca_bundle.py` refreshes it.
- A self-signed certificate on a local device is explained as normal there
  (`tls_cert_self_signed_local`), unlike on a public server.

- The app (borealis, xfangfang fork): first-run notice, home, network scan with
  progress, stop and per-host detail in study mode (evidence, reliability, why it
  matters, fix, mascot comment, lesson link), academy with 13 lessons and quizzes (EN/IT,
  with sources), 5 offline challenges, toolbox, diagnostics (network, TCP, ping,
  mDNS/SSDP, TLS and clock, raw sockets, NFC, Bluetooth LE, USB, system), settings
  (language, pace, delete data, licenses, version and commit). Same interface on PC.
- Data in `sdmc:/switch/faina/` with writes that survive power loss; progress saved.
- CI builds and opens the app on PC (screenshots in English and Italian) and checks
  that no proprietary font reaches the repository, the romfs or the SD zip.

### Changed
- The Switch build uses mbedTLS 3.6.8 LTS, built from the same pinned sources as on PC
  (entropy from libnx `randomGet()`), instead of the portlibs 2.28: TLS 1.3 servers can
  be inspected from the console. CI checks that no other mbedTLS is linked.
