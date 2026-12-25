# Contributing to Faina

Thanks for helping! Faina is a learning tool, so clarity matters as much as code.

## Ground rules

- **Scope.** Only for networks the user owns or is allowed to test. No exploits, brute
  forcing, credential testing, denial of service, or evasion of security controls.
  No piracy, keys, firmware or Nintendo material. Pull requests adding any of these
  will be closed.
- **No nmap data.** Do not copy or adapt `nmap-service-probes`, `nmap-services`,
  `nmap-os-db`, NSE scripts or other scanners' databases. Their licenses would extend
  to Faina. Write signatures from RFCs, vendor documentation and your own test servers.
- **No telemetry.** The app talks to the Internet only when the user asks.
- **No user-facing text in code.** The core returns ids and named parameters
  (`finding.telnet_open` with `port=23`); text lives in `resources/i18n/`.
- **No real network data** in issues, tests or fixtures: no SSIDs, MAC addresses,
  public IPs or banners from networks you do not own. Use `127.0.0.1`, the
  documentation ranges (`192.0.2.0/24`, `198.51.100.0/24`, `203.0.113.0/24`) or
  generic private addresses.
- **Console claims.** Say "builds for Switch" or "tested on PC". Only write "works on
  Switch" after testing on real hardware, and say which firmware/Atmosphère version.

## Development

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev
cmake --preset asan && cmake --build --preset asan && ctest --preset asan
python3 tools/check_i18n.py
python3 tools/check_tokens.py
cmake --preset app && cmake --build --preset app    # the app on PC (see README)
```

The `.nro` builds with the devkitPro Docker image (see README). Fuzzers:
`cmake --preset fuzz && cmake --build --preset fuzz`, then run e.g.
`build/fuzz/tests/fuzz/fuzz_http -max_total_time=60 tests/fuzz/corpus/fuzz_http`.

Tests talk only to servers they start on `127.0.0.1`. Never add a test that contacts
another host.

## Current state (keep this section true)

- Works and is tested on PC (Linux in CI on every change; macOS by hand before each release): discovery, port scan, service
  identification, HTTP and TLS checks, toolbox, JSON export, English and Italian.
- **0.2 "Your network" (v0.2.0, stable)**: case log with scan comparison (#29), trust
  ledger (#30), UPnP port mappings (#25), what devices reveal (#28), DNS comparison
  (#27), guest Wi-Fi isolation (#26); tested on PC against fake routers, responders and
  resolvers on 127.0.0.1, and on a Switch Lite (firmware 20.0.1, Atmosphère 1.9.0):
  v0.2.0-alpha.1 on 2026-12-23 (#89), the alpha.2 fixes for #92, #93 and #76 on
  2026-12-24 (`docs/CONSOLE_TEST.md` section 12, with 10.5 and 11.15). v0.2.0 is the
  same code as alpha.2. **The guest test is not verified on hardware** (#94, help
  wanted). The PC UI check under ASan (`app_shots.py --ui-check`) covers back, modals
  and list rebuilds.
- **0.3 "USB Script Studio" (v0.3.0-alpha.1, pre-release)**: script language and
  parser (#17), layouts (#18), engine with simulator and stop (#19), USB output behind
  `KeyboardDevice` with NXHID's `usb:ds` code (#20), editor (#21), library (#22), safety
  rules and the run gate (#23), BadUSB lesson (#24); decisions 0028, 0029. Tested on PC
  (unit tests with fake outputs and a fake USB device, screenshots, UI check). The USB
  spike (#16, decision 0030) showed on a Switch Lite that sending is feasible, **with a
  macOS host only; Windows and Linux not verified** (#104). **The app's studio is not
  tested on a console yet** (`docs/CONSOLE_TEST.md` section 13, #102).
- App (borealis): builds for Switch and for PC in CI; on PC every screen is opened in
  English and Italian against loopback test servers (job "App (PC)").
- On a console (Switch Lite, firmware 20.0.1, Atmosphère 1.9.0, 2026-12-22; v0.1.0 is
  the same app as v0.1.0-alpha.3, results in #12 and #13; the 0.1.1 fixes passed with
  v0.2.0-alpha.1 and alpha.2, #80): tested and working are start,
  buttons, stick and touch, the first-run notice, language, network diagnostics (12 BSD
  sessions, TCP open/closed with `getpeername()`, ping, mDNS/SSDP, TLS 1.3 and the
  wrong-clock hint), a full scan of a home network from a game and from the album (25 of
  26 devices; heap 3023 of 3175 MiB free from a game, 103 of 247 from the album),
  study mode, scan report, stop with X, network loss, closing during a scan, lessons
  with tables and code, quizzes and XP, challenges with Copy, toolbox, raw sockets on
  `bsd:s` and back, NFC tag detection (no NDEF), opening the Bluetooth and USB services,
  deleting data. **Fixed in 0.1.1 and verified on the console:** stopping the scan when
  the console sleeps (#75, decision 0023, noticed by the jump of the clocks); device
  kinds for AirPlay computers (with the mDNS model of 0.2) and NAS with RTSP (#76).
  **Not tested:** other console models and firmware, NFC NDEF, Bluetooth scanning, USB
  keyboard (#16), the guest Wi-Fi test (#94).
- Website: `site/` (Astro + Starlight), published from `main` to
  https://lapht.github.io/faina/; lessons come from `content/lessons/` like in the app.
  Console versions on the installation page: `site/src/data/console-tests.json`.
- Visual identity: approved and in `brand/` (CC BY-SA 4.0; fonts under the OFL).
  The screens in `brand/screens/` are mock-ups, not the app.
- See `docs/decisions/` for the reasoning behind the main choices.

## Pull requests

- Small, focused PRs. Conventional commit messages in English
  (`feat(core): ...`, `fix(cli): ...`, `docs: ...`).
- CI must be green: build and tests on Linux, ASan/UBSan, the app on PC, translation
  and signature checks, fuzz smoke run, `.nro` build, the website (build, internal
  links, HTML, accessibility). macOS is not part of this CI: its hosted
  runners can stay queued until GitHub cancels the job. The maintainer starts
  `.github/workflows/macos.yml` by hand before each release
  (`docs/decisions/0020-macos-manual.md`).
- Add tests for parsers and anything that reads network data. Do not disable tests.
- New findings: add the id to `core/src/findings.cpp`, English strings
  (`title`, `explain`, `fix`, optional `quip`) in `resources/i18n/en-US/finding.json`,
  and a lesson if none fits. Italian is welcome in the same PR.

## Artwork and colours

Follow the brand guide, [brand/BRAND.md](brand/BRAND.md): logo use, palette, type sizes,
the mascot's sprites and voice, icon grid. Artwork is CC BY-SA 4.0 and is rebuilt from
the scripts in `brand/source/` (see its README); do not edit the approved images by
hand, and keep their Content Credentials metadata. Colours live in `brand/tokens.json`;
if you change one, update `tokens/tokens.css` and `tokens/faina_colors.h` too:
`tools/check_tokens.py` fails in CI otherwise. In the app use the PNG atlases, scaled by
whole numbers with nearest-neighbour filtering.

## Translations and lessons

See [docs/TRANSLATING.md](docs/TRANSLATING.md). You can do it entirely from the GitHub
website.

## USB Studio scripts

Scripts are for computers the user owns or may test. Built-in examples
(`content/scripts/`) only type harmless text into an editor and teach something
(layouts, speed, the lesson). Pull requests that add payloads which download, hide,
disable protections, steal data or persist are closed. Any change that could reach the
USB output keeps the rules of decision 0028: simulation first, a confirmation for every
run (`RunGate`), no start on cable or file open, any button stops.

## Code style

C++17, `.clang-format` (Google style, 120 columns). Treat all network input as hostile:
size limits, timeouts, bounded parsers, `sanitizeForDisplay()` before showing anything.
