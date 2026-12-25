# Changelog

All notable changes are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and versions follow
[Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.3.0-alpha.2] - 2026-12-25

Second pre-release of 0.3 "USB Script Studio", after the USB spike (#16). **The studio
builds for Switch and is tested on PC only**; sending is shown feasible by the spike
with a Mac, **Windows and Linux are not verified** (#104). Console test:
`docs/CONSOLE_TEST.md` section 13 (#102).

### Changed
- **USB spike result** (#16, decision 0030): sending keys over USB is feasible. The
  maintainer ran usb-spike-1 on a Switch Lite (firmware 20.0.1, Atmosphère 1.9.0) with
  a Mac: it typed its line, and stop by button, HOME, exit, unplugged cable, console
  standby and Mac sleep left no key pressed; enumeration 413 ms. Started from the album
  it worked too (observed, no log). **Only verified with a macOS host; Windows and
  Linux are not verified** (#104, help wanted).
- USB Studio (#20): the runner thread now stops a run by itself when Faina loses the
  focus (HOME or a system screen) or the console sleeps (a clock jump), as the spike
  did, instead of waiting for the UI thread or the resume hook. New stop reasons
  "Stopped: you left Faina" and "Stopped: the console was asleep".
- The album message on the send screen appears only when the USB keyboard could not be
  set up; starting from the album is not refused.

### Tests
- The PC UI check (`app_shots.py --ui-check`, CI job "App UI check (ASan)") now writes
  a ten-line script in the studio, checks and simulates it to the end twice at
  1280x720: with buttons only, and with touch only (real taps and swipes on the window,
  text through the on-screen dialog), in English and Italian (#21). An oversized and a
  binary file open as an error, not a crash.
- Runner tests for focus loss, both kinds of clock jump and the stop reason.

### Fixed
- USB spike: the log is synced to the card after every line (`fsync`; libnx `fflush`
  alone does not flush the file), and the screen shows how many lines are on the card.
  The app was not affected: its files were already synced.

## [0.3.0-alpha.1] - 2026-12-24

First pre-release of 0.3 "USB Script Studio": write, check and simulate keyboard
scripts, send them to a computer as a USB keyboard, and learn how BadUSB works and how
to stop it. **Builds for Switch and is tested on PC only; sending over USB is not
verified on a console** (it depends on the USB spike, #16). The console test is
`docs/CONSOLE_TEST.md` section 13 (#102).

### Added
- **USB Studio** on the home screen (#21, #22): Safe Lab examples (read-only, each with
  a layout and a lesson), your own scripts in `sdmc:/switch/faina/scripts/` (`.txt` and
  `.ducky`, import and export by copying), an editor with line numbers, errors next to
  the line, a command palette, the console keyboard, duplicate, move, delete, undo and
  redo, search, go to line and autosave. Touch and buttons.
- **Script language** (#17, `docs/SCRIPTS.md`, decision 0028): `TYPE`, `TYPELN`,
  `PRESS`, `WAIT`, `KEY_WAIT`, `LINE_WAIT`, `REPEAT`, comments; it also reads the common
  subset of other keyboard scripts (compatible with a subset of DuckyScript). Every
  unsupported command is an error with its line; hard limits on size, lines, expansion
  and time; checks for delays, repeats, length and run time.
- **Keyboard layouts** as data (#18, `data/layouts/`, `docs/LAYOUTS.md`): English (US)
  and Italian; a character the chosen layout cannot type is an error with line and
  column. `tools/check_layouts.py` in CI.
- **Simulator** (#19): play, pause, step, to the end; what a computer with the chosen
  layout would receive. `faina-cli script check|simulate|layouts`.
- **Send over USB** (#20, decision 0029): the console as a USB keyboard through
  `usb:ds` (code from NXHID, MIT), opened only when you press Connect.
- **Safety** (#23): a run needs a simulation of that script and layout to the end, an
  explanation for custom scripts the first time and a confirmation for every run with
  Cancel selected; any button, a touch on STOP, HOME, sleep, an unplugged cable,
  leaving the screen and closing Faina stop it, and the last report releases every key.
- Lesson and quiz "How BadUSB works and how to stop it" (#24), English and Italian,
  with sources; every defense says what it does not cover.
- Fuzz target `fuzz_script`.

### Changed
- "Delete my data" also deletes your scripts.

Also published on 2026-12-24, separately from the app: the USB spike test build
`usb-spike-1` (#16, `spikes/usb-keyboard/`, `docs/USB_SPIKE_TEST.md`).

## [0.2.0] - 2026-12-24

First stable release of 0.2 "Your network". **The same code as 0.2.0-alpha.2**; only
the version changes. Tested on a Switch Lite (firmware 20.0.1, Atmosphère 1.9.0):
v0.2.0-alpha.1 on 2026-12-23 (#89) and the alpha.2 fixes on 2026-12-24
(`docs/CONSOLE_TEST.md` section 12, 12.1-12.8, with 10.5 and 11.15): #92, #93 and #76
are verified on hardware. **The guest Wi-Fi isolation test is not verified on
hardware** (#94, help wanted). For the changes since 0.1.1 see 0.2.0-alpha.1 and
0.2.0-alpha.2 below.

## [0.2.0-alpha.2] - 2026-12-23

Fixes for the four bugs of the v0.2.0-alpha.1 console test (Switch Lite, firmware
20.0.1, Atmosphère 1.9.0, #89). No new features. **The fixes build for Switch and are
tested on PC only**; the targeted console checks are `docs/CONSOLE_TEST.md` section 12.
**The guest Wi-Fi isolation test is not verified on hardware** (#94, help wanted).

### Fixed
- Crash going back from a case and after "Delete all" cases (#92). borealis calls
  `onResume()` before it gives the focus back and frees views at the end of the frame:
  rebuilding the list in `resumed()` handed the focus to a freed row. The trust ledger
  (also a check ending under a modal) and the guest test had the same bug. `Screen`
  defers `resumed()` until the pop is over; `PaneScreen` keeps old rows until the focus
  is on a new one. The guest test no longer reloads its file on resume (references not
  saved yet were lost).
- "Follow from the last scan" found no HTTPS that following by address could read
  (#93). The scan reads the certificate before probing TLS versions and retries once;
  every TLS service of the scan is listed, one without a certificate with the reason
  and "Follow and check". The device screen shows the certificate of a TLS service or
  why there is none.
- A MacBook shown as "TV or speaker" (#76). Discovery reads the mDNS TXT `model` of
  AirPlay and `_device-info` when a host announces AirPlay: `Mac*`, `MacBook*`, `iMac*`
  are computers, `AppleTV*`, `AudioAccessory*` TVs and speakers.

### Added
- Report: `discovery.hosts[].model`; `tls[].skipped`, `tls[].certificate_attempts` and
  `tls[].certificate.error_detail` (mbedTLS code and handshake step).
- CI job "App UI check (ASan)": `tools/app_shots.py --ui-check` on the new `app-asan`
  preset drives the case log, trust ledger and guest test with button presses and
  checks the focus after each step.

## [0.2.0-alpha.1] - 2026-12-23

First pre-release of 0.2 "Your network": tools that answer real questions about a home
network. **Builds for Switch and is tested on PC only**; the console test is
`docs/CONSOLE_TEST.md` section 11 (#89). The stable 0.2.0 waits for it.

### Added
- **Cases** (#29): save scans into investigations with notes and a status for each
  finding (open, fixed, accepted, false positive), compare two scans (new and missing
  devices, opened and closed ports, changed services; matches across address changes
  are labelled when uncertain), export as JSON and HTML. Plain files on the SD card,
  not encrypted (the app says so); delete one case or all. Schema
  `docs/schema/case-v1.schema.json`, decision 0024. `faina-cli compare a.json b.json`.
- **Your network** on the home screen, with:
  - **UPnP port mappings** (#25): finds the router with SSDP and lists what it forwards
    with the read-only `GetGenericPortMappingEntry`; "refused" and "not supported" are
    never shown as "no open ports"; each mapping is linked to the device and service
    of the last scan. New bounded XML parser (decision 0026).
  - **What your devices reveal** (#28): follows mDNS services to their SRV and TXT
    records and reads UPnP descriptions (only from the device that announced them);
    sorts personal names, unique identifiers, model and firmware, internal paths and
    services with rules that are data, each with a source and an uncertainty
    (`data/privacy/rules.json`). Values are masked in cases and exports unless a case
    keeps them.
  - **DNS comparison** (#27): the resolver the network gives (Switch: nifm; PC: the
    system) against one you choose; a public resolver is asked only after you confirm,
    every time, and never used in place of the network's (decision 0027).
  - **Guest Wi-Fi isolation** (#26): a guided experiment across the main and the guest
    network that survives sleep, a new address and closing the app; no SSID is saved.
  - **Trust ledger** (#30): follow the TLS identity of chosen services and see exactly
    what changed (renewed, new key, new issuer, now self-signed); load-balanced
    certificates alarm once. SSH host keys are evaluated and left out (decision 0025).
- 4 lessons with quizzes in English and Italian: UPnP port mapping, what devices
  reveal, split-horizon DNS, guest network isolation; 11 new findings.
- Reports: certificate and public key SHA-256 (`sha256`, `spki_sha256`), and the
  app's report now records `ports.probed`.
- Fuzz targets: `fuzz_xml`, `fuzz_case`; `fuzz_dns` covers TXT and CNAME.

### Changed
- Home screen: tools first (Scan, Your network, Cases, Toolbox), then Academy,
  Challenges, Diagnostics, Settings.
- Y on the scan screen offers "Add to a case" or "Save as a report file".
- "Delete all data" also removes cases, exports, the trust ledger and the guest test.

## [0.1.1] - 2026-12-22

Fixes the two known limits of 0.1.0. Builds for Switch and is tested on PC; the console
test of these fixes is #80.

### Fixed
- Device kind: computers that announce AirPlay are no longer shown as "TV or speaker"
  when they also share files or allow remote login, and a NAS that also serves RTSP is
  no longer shown as a camera (#76).
- Sleep during a scan: the app now asks the system for the resume message and also
  watches the clocks, so a scan stops as *Interrupted* ("The console went to sleep")
  after wake-up instead of carrying on. The scan screen and the saved notes say which
  of the two noticed it (#75, decision 0023).

### Changed
- `docs/CONSOLE_TEST.md` section 10 checks the 0.1.1 fixes.

## [0.1.0] - 2026-12-22

First stable release. The app is the same as v0.1.0-alpha.3: only the version changes
(`0.1.0` in the `.nro` metadata).

### Tested on a console
v0.1.0-alpha.3 on a Switch Lite (firmware 20.0.1, Atmosphère 1.9.0) on 2026-12-22,
`docs/CONSOLE_TEST.md` (#12, #13), together with the alpha.2 run for the steps that had
already passed:
- First-run notice accepted with A and with a finger; the alpha.3 fixes (section 9)
  passed.
- Home network scan from a game: completed, 25 devices found out of the 26 the router
  lists (the missing one is a phone with Wi-Fi asleep); study mode, saved report, stop
  with X, Wi-Fi off during a scan and closing during a scan passed.
- Scan from the album: works; heap 103 MiB free of 247. From a game: 3023 MiB free of
  3175.

### Known limits
- Sleep during a scan is not detected: after wake-up the scan carries on instead of
  stopping (#75).
- Device kinds: computers that announce AirPlay are shown as TV or speaker, and a NAS
  can be shown as a camera (#76).

## [0.1.0-alpha.3] - 2026-12-22

Fixes from the first console test (v0.1.0-alpha.2 on a Switch Lite, firmware 20.0.1,
Atmosphère 1.9.0; results in #12). The network scan could not run on that test, so it
is still unverified on hardware: this is the version to test next (`docs/CONSOLE_TEST.md`).

### Fixed
- Scan: "Not enough memory" every time, so no scan could start (#63). Free memory was
  measured at process level, where libnx/hbloader give almost everything to the heap at
  start-up; it is now the free space inside the heap. The message gives free and needed
  MB; Diagnostics → System shows heap size, allocated and free.
- First-run notice: holding A (or the bar) filled the bar but the home screen did not
  open until the next start (#64).
- Challenge, Academy and home screens did not refresh when coming back to them
  ("Solved", lesson read, quiz score, level/XP) (#65).
- Diagnostics → System showed the launch mode as a raw id (#66).
- TLS diagnostic: with a wrong console clock it now says to correct date and time in the
  console's settings (#70).
- Diagnostics: the status of the selected test was amber on amber and could not be
  read; statuses now sit in a dark chip.
- Quiz: answers are marked "Right" and "Wrong" instead of the severity words "OK" and
  "At risk".

### Added
- Lessons show tables, numbered lists, code blocks and sub-headings (#67).
- Toolbox: Copy for every tool result (X, the hint bar or the row under the result;
  choose the value when there are several). In a challenge the answer keyboard opens with
  what was copied (#69).
- `tools/app_shots.py --lessons`: screenshots of every lesson, page by page.
- Draft release notes for 0.1.0 in `docs/releases/v0.1.0.md`.

### Changed
- Quiz: after an answer, A goes to the next question (R still works) and the hint bar
  says so (#68).
- `docs/CONSOLE_TEST.md`: version alpha.3; the scan section still to test; targeted
  checks for the fixes.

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
