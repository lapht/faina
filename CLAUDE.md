# Faina: notes for coding agents

Faina (*Sniff. Learn. Defend.*) is a GPL-3.0-or-later homebrew app for Nintendo Switch
(Atmosphère) that analyzes the user's own network and explains each result. This repo
holds the engine (`core/`), a PC CLI (`cli/`), the app (`app/`, borealis UI, Switch and
PC), data, lessons, quizzes, translations and the website (`site/`, decision 0022).

## Commands

```sh
cmake --preset dev && cmake --build --preset dev && ctest --preset dev    # gcc/clang, Debug, -Werror
cmake --preset asan && cmake --build --preset asan && ctest --preset asan # ASan + UBSan, Switch mbedTLS config
cmake --preset fuzz && cmake --build --preset fuzz                        # clang + libFuzzer, targets in build/fuzz/tests/fuzz
cmake --preset app && cmake --build --preset app                          # the app on PC (X11/GL dev packages)
python3 tools/app_shots.py build/app/app/faina shots                      # screenshots of every screen, EN+IT (Xvfb)
cmake --preset app-asan && cmake --build --preset app-asan                # the app on PC with ASan + UBSan
python3 tools/app_shots.py build/app-asan/app/faina out --ui-check         # back/modals/rebuilds (#92), studio by buttons and touch (#21; xdotool)
python3 tools/check_fonts.py --repo                                       # no proprietary fonts anywhere
python3 tools/check_i18n.py                                               # translations
python3 tools/check_tokens.py                                             # brand colours
python3 tools/update_ca_bundle.py --verify                                # CA list matches its pin
python3 tools/nro_assets.py build/switch/faina.nro --list                 # .nro icon and romfs
python3 tools/check_link_map.py build/switch/faina.map                    # one mbedTLS (3.6) in the .nro
build/dev/cli/faina-cli signatures check                                  # signatures
(cd site && npm ci && npm run build && npm run check)                     # website: build, links, HTML, accessibility
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/src" -w /src devkitpro/devkita64:20260219 \
  sh -c 'cmake -S . -B build/switch -G Ninja -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build build/switch'
```

## Architecture

- `core/include/faina/`: public API. `platform.hpp` is the only PC/Switch seam (ICMP
  socket type, interfaces, clocks, randomness). PC impl: `core/src/platform_posix.cpp`;
  Switch impl: `app/source/platform_switch.cpp`.
- `engine.hpp`: single-threaded non-blocking TCP engine (`poll`, bounded in-flight,
  pacing, cancel, progress). Port scan, identification, TLS probes and HTTP use it.
- `discovery.hpp` (ICMP/mDNS/SSDP/TCP), `scan.hpp` (ports + identification),
  `signatures.hpp` (own JSON format, linear matcher), `http.hpp`, `tls.hpp` (hand-built
  ClientHello for version probing; mbedTLS for certificates and HTTPS), `toolbox.hpp`,
  `report.hpp` (JSON schema v1), `i18n.hpp` (borealis-compatible catalog),
  `findings.hpp` (catalog of every finding id, severity, lesson, params).
- `parsers.hpp`: every parser of network data (HTTP, DNS/mDNS with TXT, TLS, XML); each
  has a fuzz target in `tests/fuzz/`.
- 0.2 "Your network": `compare.hpp` (scan comparison, also `faina-cli compare`),
  `upnp.hpp` (read-only port mappings), `privacy.hpp` (mDNS/SSDP, rules in
  `data/privacy/rules.json`), `dns_check.hpp`. In `app/logic/`: `case_log` (cases,
  schema `docs/schema/case-v1.schema.json`), `trust_ledger`, `guest_test`, `job` (one
  background job per tool, kept in the app context).
- `app/logic/` (`faina_applogic`, no UI): storage (atomic writes with .bak/.tmp
  recovery), settings, progress, `ScanSession` (worker thread, snapshot, stop reasons),
  diagnostics, lessons, quizzes, challenges. Tested in `tests/unit/test_app_logic.cpp`.
- `app/source/`: borealis screens in `ui/`, `services_switch.cpp` / `services_pc.cpp`
  (data dir, nifm, launch mode, console-only diagnostics). borealis' `switch_wrapper.c`
  initialises sockets/romfs before `main`: never initialise them again.

## Rules

- Code, commits (conventional), issues and technical docs in English. App, lessons and
  site in English and Italian; `en-US` is the reference locale.
- No user-facing text in code: return ids + named params; strings go in
  `resources/i18n/<locale>/*.json` with `{name}` placeholders. Tests check that every id
  used in `core/src`, `cli`, `app/source` exists in English.
- Treat network input as hostile: size limits, timeouts, bounded parsers,
  `sanitizeForDisplay()` before display/export. Fuzz new parsers.
- Switch constraints: `bsd:u` allows `SOCK_RAW` only for IPv4 ICMP; libnx defaults to 3
  BSD sessions, so never block in socket calls; `fcntl` only as `F_SETFL, O_NONBLOCK`;
  no `socketpair`. Verify libnx APIs in its headers/sources, not from memory.
- mbedTLS 3.6 LTS everywhere, built from the pinned tarball; on Switch with
  `cmake/mbedtls/switch_config.h`. Never link the portlibs mbedTLS 2.28 (or portlibs
  libraries that pull it in, such as curl). See decision 0014.
- Never claim something "works on Switch": say it builds for Switch / is tested on PC.
  The maintainer tests on hardware.
- Tests only use servers on 127.0.0.1 that they start. No real network data in the repo
  (SSIDs, MACs, public IPs, banners). No committed private keys (certs are generated).
- Work on branches, small PRs, merge when CI is green. No force push to `main`, never
  disable tests to make CI pass. Use the GitHub noreply email in commits.
- Record non-obvious choices in `docs/decisions/`.
- macOS CI is manual (`macos.yml`, `workflow_dispatch`): start it on the commit to
  release before every tag; retry at most twice if no runner arrives, then note
  "macOS not verified" in the release (decision 0020).
- Never add Nintendo fonts: borealis' `resources/font/` is deleted at download;
  `tools/check_fonts.py` checks the repo, romfs and zip (decision 0017).
- borealis gives the focus back after `onResume()` and frees views at the end of the
  frame: never free a focused (or focus-saved) view. `Screen` defers `resumed()` until
  the pop is over; `PaneScreen::clearList()` keeps old rows until the focus is on a new
  one. Rebuild lists only through `PaneScreen` (#92).
- The UI never blocks on the network: engine calls run on `app::Worker` threads; UI
  updates go through `brls::sync`. Data only in `sdmc:/switch/faina/` via
  `app::writeFileAtomic`.
- Visual identity: follow `brand/BRAND.md`. Do not redraw, recolour, recompress or
  strip metadata (C2PA) from files in `brand/`; rebuild with `brand/source/all.sh` into
  a temporary folder and compare with `compare.py`. `brand/tokens.json` is the colour
  source. The app uses the PNG atlases from romfs `brand/`, never the SVGs. The
  mock-ups in `brand/screens/` are not screenshots and do not define features; the
  default-password sample line must not be used (Faina tests no credentials).

## Limits of the project

Only networks the user owns or may test. No exploits, brute force, credential testing,
DoS or evasion. No piracy, keys, firmware or Nintendo material; not affiliated with
Nintendo. No nmap data files or derivatives (NPSL). No telemetry; Internet only on user
request. Not in 0.1 and 0.2: CVEs, UDP port scan, IPv6; NFC, Bluetooth and USB only as
read-only diagnostics (decision 0019). The 0.2 network tools only read: no UPnP action
that changes the router, no SSH login (decisions 0025, 0026), a public DNS resolver only
after asking each time (0027). 0.3 USB Script Studio: scripts only for computers the user
owns or may test; built-in examples only type harmless text into an editor (no payloads
that download, hide, disable protections, steal data or persist); simulation first, a
confirmation for every USB run through `RunGate`/`RunPermit`, never a start on cable,
app start or file open, any button stops (decisions 0028, 0029). Never call custom
scripts safe or a sandbox. The USB spike (#16, decision 0030) proved sending feasible
with a macOS host only: Windows and Linux are "not verified" (#104) everywhere, and the
app's USB sending is not verified until the maintainer runs CONSOLE_TEST section 13.

## State

See `CONTRIBUTING.md` ("Current state") and `CHANGELOG.md`.
