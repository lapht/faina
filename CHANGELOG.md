# Changelog

All notable changes are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and versions follow
[Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added
- Draft release notes for 0.1.0 in `docs/releases/v0.1.0.md`.

### Fixed
- Diagnostics: the status of the selected test was amber on amber and could not be
  read; statuses now sit in a dark chip.
- Quiz: answers are marked "Right" and "Wrong" instead of the severity words "OK" and
  "At risk".

## [0.1.0-alpha.2] - 2026-12-22

Second alpha, the one to test on a console (`docs/CONSOLE_TEST.md`). Builds for Switch
and tested on PC; not yet verified on hardware.

### Added
- Website in English and Italian at https://lapht.github.io/faina/ (`site/`): home,
  download with checksums of the newest release, installation guide, the app's lessons,
  contributing with translation status, FAQ. CI builds it and checks links, HTML and
  accessibility on every pull request. (Not part of the app.)
- `tools/check_i18n.py --json` writes the completion of each language.
- `docs/publishing/`: Homebrew App Store package draft (not submitted).

### Fixed
- TCP diagnostics: if every control port (1 and 9) looks open, the result is "failed"
  even when the silent address times out; before, it was "inconclusive" and could hide
  the fault it looks for. If only some look open, it stays "inconclusive" with an
  explanation. Each port that looks open is also checked with `getpeername()` on a
  separate connection, recorded as a hint (the verdict does not change).
- Scan screen: "X Stop" disappears when the scan ends, stops or fails; "Y Save report"
  appears only when there is a report to save.
- Diagnostics results stay until Faina closes instead of being lost when leaving the
  screen.

### Changed
- `docs/CONSOLE_TEST.md`: version to test at the top, duration from the sum of the
  steps, copy the files before deleting data, TCP and TLS steps matched to the code,
  checksum commands for Linux and macOS, copying through hekate's USB mode, a table for
  the home network scan (#13).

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
