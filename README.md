<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="brand/logo/lockup.svg">
    <source media="(prefers-color-scheme: light)" srcset="brand/logo/lockup-on-light.svg">
    <img alt="Faina" src="brand/logo/lockup-on-light.svg" width="360">
  </picture>
</h1>

<p align="center"><strong>Sniff. Learn. Defend.</strong></p>

> **Status: 0.1.1; 0.1.0 tested on one console.** v0.1.0 (the same app as
> v0.1.0-alpha.3) was tested on a Switch Lite (firmware 20.0.1, Atmosphère 1.9.0) on
> 2026-12-22 ([#12](https://github.com/lapht/faina/issues/12)): start and controls,
> network diagnostics (12 sessions, TCP open/closed, ping, mDNS/SSDP, TLS 1.3), a full
> scan of a home network from a game and from the album (25 of 26 devices found), study
> mode, lessons, quizzes, challenges, toolbox, raw sockets, NFC tag detection, the
> Bluetooth and USB services, saving reports and deleting data worked. v0.1.1 fixes its
> two known limits, sleep during a scan ([#75](https://github.com/lapht/faina/issues/75))
> and device kinds ([#76](https://github.com/lapht/faina/issues/76)); the fixes build for
> Switch and are tested on PC, the console test is
> [#80](https://github.com/lapht/faina/issues/80). Other consoles and firmware versions
> are untested. The network engine and `faina-cli` work on PC.
>
> **Pre-release: v0.2.0-alpha.2 "Your network"** adds cases, UPnP port mappings, what
> devices reveal, DNS comparison, a guest Wi-Fi isolation test and a trust ledger.
> v0.2.0-alpha.1 was tested on the same Switch Lite on 2026-12-23
> ([#89](https://github.com/lapht/faina/issues/89)); alpha.2 fixes the four bugs found
> there (two crashes [#92](https://github.com/lapht/faina/issues/92), the trust ledger
> from a scan [#93](https://github.com/lapht/faina/issues/93), Macs shown as TVs
> [#76](https://github.com/lapht/faina/issues/76)), tested on PC only; the checks are
> `docs/CONSOLE_TEST.md` section 12. **The guest Wi-Fi isolation test is not verified
> on hardware** ([#94](https://github.com/lapht/faina/issues/94), help wanted). The
> stable release is still 0.1.1.

**Website: [lapht.github.io/faina](https://lapht.github.io/faina/)** ·
[Download](https://lapht.github.io/faina/download/) ·
[Installation guide](https://lapht.github.io/faina/install/) ·
[Lessons](https://lapht.github.io/faina/lessons/) ·
[FAQ](https://lapht.github.io/faina/faq/) ·
[Roadmap](https://github.com/lapht/faina/issues/56)

Faina is an open-source homebrew app for the Nintendo Switch (Atmosphère): a pocket
lab for learning network security. It examines **your** network and explains every
result: what it is, why it matters, how to fix it. Try, understand, defend.

A sleepless, cynical mascot comments on what it finds ("Telnet open. In 2026. Bold."),
but the jokes never replace the technical explanation.

<table>
  <tr>
    <td><img src="site/public/screenshots/en/05-scan-done.png" alt="Network scan finished, one device listed with its risk" width="420"></td>
    <td><img src="site/public/screenshots/en/06-host.png" alt="Study mode for a device: findings, evidence and fix" width="420"></td>
  </tr>
  <tr>
    <td colspan="2" align="center"><em>PC version with test data; no console screenshots yet</em></td>
  </tr>
</table>

Faina is not affiliated with Nintendo. It contains no Nintendo code, keys, firmware or
assets, and it will not help with piracy.

## Use it responsibly

Scan only networks you own or are allowed to test. Faina targets the local network by
default, refuses public addresses unless you confirm you are authorized, limits the
network size, and keeps a slow pace. It does no exploitation, no brute forcing, no
credential testing and no denial of service. It sends no telemetry and contacts the
Internet only when you ask it to.

## What it does

| Area | Details |
|---|---|
| Host discovery | ICMP echo, TCP probes (a refusal proves a host exists), mDNS, SSDP |
| Port scan | TCP connect, quick profile or your own list, progress, cancel |
| Service identification | banners and harmless requests matched against Faina's own signatures, with evidence and confidence |
| HTTP checks | security headers, redirect to HTTPS, information exposed by the server, cookie flags |
| TLS checks | accepted versions (SSL 3.0 - TLS 1.3, via a hand-built ClientHello), certificate expiry, name, chain, key and signature strength; no verdict on expiry if the clock is implausible |
| Offline toolbox | hashes, Base64, hex, URL encoding, JWT decoding (decoding is not verifying), subnet calculator |
| Export | versioned JSON report (`docs/schema/report-v1.schema.json`) |
| Academy | 13 lessons (17 in 0.2), each with a short quiz with sources; progress saved on the SD card |
| Challenges | 5 offline capture-the-flag puzzles solved with the toolbox |
| Diagnostics | manual tests of what the console allows: network, TCP, ping, mDNS/SSDP, TLS and clock, raw sockets, NFC, Bluetooth LE, USB, system |
| Languages | English and Italian (follows the console, or chosen in Settings); community translations welcome |

New in 0.2 (pre-release; alpha.1 tested on one console except the guest test, alpha.2 fixes tested on PC):

| Area | Details |
|---|---|
| Cases | save scans with notes and a status per finding, compare two scans (matches across address changes labelled when uncertain), export JSON and HTML; `faina-cli compare` |
| UPnP port mappings | what the router forwards, read with `GetGenericPortMappingEntry` only; refused and not supported shown as such |
| What devices reveal | mDNS SRV/TXT and UPnP descriptions sorted by rules with a source (`data/privacy/rules.json`); values masked when saved |
| DNS comparison | the network's resolver against one you choose; a public resolver only after asking, every time |
| Guest Wi-Fi isolation | guided experiment across two networks; survives sleep and closing the app; no SSID saved. **Not verified on hardware** (#94) |
| Trust ledger | follow TLS identities and see what changed: renewed, new key, new issuer, now self-signed |

## Build and test on PC

Requirements: CMake 3.25+, Ninja, a C++17 compiler (GCC or Clang), Python 3, network
access for the first configure (dependencies are downloaded and checked by SHA-256).

```sh
git clone https://github.com/lapht/faina.git
cd faina
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Other presets: `release`, `asan` (AddressSanitizer + UBSan, with mbedTLS built in the
Switch configuration), `fuzz` (clang + libFuzzer).

On Linux, ICMP without root needs `net.ipv4.ping_group_range` to include your group
(most distributions allow it by default). Without it, discovery uses the other methods.

## Try faina-cli

```sh
B=build/dev/cli/faina-cli
$B help
$B discover                              # your local network
$B scan 192.168.1.10                     # quick profile + service identification
$B scan 192.168.1.10 --ports 1-1024 --json report.json
$B http http://192.168.1.10
$B tls 192.168.1.10:443 --sni printer.home.arpa
$B tool jwt eyJhbGciOi...
$B tool subnet 192.168.1.77/26
$B lesson --list
$B --lang it scan 192.168.1.10           # Italian
```

## Run the app on PC

The app has the same interface on PC, for development and screenshots. On Linux it
needs the X11 and OpenGL development packages (Debian/Ubuntu: `libx11-dev libxrandr-dev
libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev libxkbcommon-dev libdbus-1-dev`).

```sh
cmake --preset app && cmake --build --preset app
build/app/app/faina          # Enter = A, Esc = B, arrows; data in ~/.local/share/faina
python3 tools/app_shots.py build/app/app/faina shots   # every screen, EN and IT (needs Xvfb)
```

## Build the Switch app

With Docker, using the official devkitPro image:

```sh
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/src" -w /src devkitpro/devkita64:20260219 \
  sh -c 'cmake -S . -B build/switch -G Ninja -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build build/switch'
```

The result is `build/switch/faina.nro`. Copy it to `sd:/switch/faina/faina.nro` and
start it from the Homebrew Menu; starting it from a game (hold R) gives it more memory
and network sessions than starting it from the album. It writes only to
`sd:/switch/faina/`. CI builds it on every pull request (artifact `faina-nro`).

## Deploy / releases

The website is built and published by `.github/workflows/site.yml` from `main`
(`cd site && npm ci && npm run dev` to work on it locally).

Pushing a tag `vX.Y.Z` runs `.github/workflows/release.yml`: build, tests, then a GitHub
release with `faina.nro`, `faina-sd.zip` (contains `switch/faina/faina.nro`) and
`SHA256SUMS`. Tags with a suffix such as `v0.1.0-alpha.1` become pre-releases.
Checklist: [docs/RELEASING.md](docs/RELEASING.md). CI runs on Linux (and the Switch
toolchain) for every change; the macOS build and tests are started by hand before
each release (`.github/workflows/macos.yml`).

## Repository layout

```
core/            engine in C++17, no libnx or UI dependency
cli/             faina-cli, to use and test the engine on PC
app/             the app (borealis UI, Switch and PC); app/logic/ has no UI dependency
data/signatures/ service signatures, written by us
content/         lessons (Markdown) and quizzes per language, offline challenges
data/ca/         Mozilla's CA list (curl extract), pinned by date and SHA-256
resources/i18n/  interface strings, one folder per language (borealis layout)
brand/           visual identity: logo, mascot, icons, fonts, colours (see brand/BRAND.md)
tests/           unit, integration (loopback only) and fuzz tests
docs/            design notes, decisions, translation and signature guides, publishing material
site/            website (Astro + Starlight), published to lapht.github.io/faina
tools/           checkers (translations, colours, fonts, CA list, link map), .nro reader, screenshots
```

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md), [docs/TRANSLATING.md](docs/TRANSLATING.md)
(no programming needed) and [docs/SIGNATURES.md](docs/SIGNATURES.md). For artwork,
colours, type and the mascot's voice, follow the brand guide,
[brand/BRAND.md](brand/BRAND.md). Security issues: [SECURITY.md](SECURITY.md).

## License

| What | License |
|---|---|
| Code, including the scripts in `brand/source/` and `tools/` | GPL-3.0-or-later ([LICENSE](LICENSE)) |
| Artwork in `brand/`: logo, mascot, icons, scenes, mock-ups, social preview | CC BY-SA 4.0 ([brand/LICENSE](brand/LICENSE)) |
| Fonts in `brand/fonts/`: Sofia Sans, JetBrains Mono | SIL Open Font License 1.1 (`brand/fonts/OFL-*.txt`) |

Third-party components and their licenses: [THIRD_PARTY.md](THIRD_PARTY.md).
