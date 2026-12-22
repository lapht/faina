<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="brand/logo/lockup.svg">
    <source media="(prefers-color-scheme: light)" srcset="brand/logo/lockup-on-light.svg">
    <img alt="Faina" src="brand/logo/lockup-on-light.svg" width="360">
  </picture>
</h1>

<p align="center"><strong>Sniff. Learn. Defend.</strong></p>

> **Status: in development.** Version 0.1 is not released. The network engine and
> `faina-cli` work on PC; the Switch app is a minimal `.nro` that links the engine and
> shows its version. Nothing has been tested on a console yet.

Faina is an open-source homebrew app for the Nintendo Switch (Atmosphère): a pocket
lab for learning network security. It examines **your** network and explains every
result: what it is, why it matters, how to fix it. Try, understand, defend.

A sleepless, cynical mascot comments on what it finds ("Telnet open. In 2026. Bold."),
but the jokes never replace the technical explanation.

<table>
  <tr>
    <td><img src="brand/screens/en/home.png" alt="Design mock-up of the home screen, with sample data" width="420"></td>
    <td><img src="brand/screens/en/host.png" alt="Design mock-up of a host detail screen, with sample data" width="420"></td>
  </tr>
  <tr>
    <td colspan="2" align="center"><em>Design mock-up, sample data</em></td>
  </tr>
</table>

These are design mock-ups, not screenshots: the Switch interface is not built yet, and
they show sample data and planned sections.

Faina is not affiliated with Nintendo. It contains no Nintendo code, keys, firmware or
assets, and it will not help with piracy.

## Use it responsibly

Scan only networks you own or are allowed to test. Faina targets the local network by
default, refuses public addresses unless you confirm you are authorized, limits the
network size, and keeps a slow pace. It does no exploitation, no brute forcing, no
credential testing and no denial of service. It sends no telemetry and contacts the
Internet only when you ask it to.

## What it does (0.1)

| Area | Details |
|---|---|
| Host discovery | ICMP echo, TCP probes (a refusal proves a host exists), mDNS, SSDP |
| Port scan | TCP connect, quick profile or your own list, progress, cancel |
| Service identification | banners and harmless requests matched against Faina's own signatures, with evidence and confidence |
| HTTP checks | security headers, redirect to HTTPS, information exposed by the server, cookie flags |
| TLS checks | accepted versions (SSL 3.0 - TLS 1.3, via a hand-built ClientHello), certificate expiry, name, chain, key and signature strength; no verdict on expiry if the clock is implausible |
| Offline toolbox | hashes, Base64, hex, URL encoding, JWT decoding (decoding is not verifying), subnet calculator |
| Export | versioned JSON report (`docs/schema/report-v1.schema.json`) |
| Languages | English and Italian; community translations welcome |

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

## Build the Switch app

With Docker, using the official devkitPro image:

```sh
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/src" -w /src devkitpro/devkita64:20260219 \
  sh -c 'cmake -S . -B build/switch -G Ninja -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build build/switch'
```

The result is `build/switch/faina.nro`. Copy it to `sd:/switch/faina/faina.nro` and
start it from the Homebrew Menu. CI builds it on every pull request (artifact
`faina-nro`).

## Deploy / releases

Pushing a tag `vX.Y.Z` runs `.github/workflows/release.yml`: build, tests, then a GitHub
release with `faina.nro`, `faina-sd.zip` (contains `switch/faina/faina.nro`) and
`SHA256SUMS`. Tags with a suffix such as `v0.1.0-alpha.1` become pre-releases.
Checklist: [docs/RELEASING.md](docs/RELEASING.md).

## Repository layout

```
core/            engine in C++17, no libnx or UI dependency
cli/             faina-cli, to use and test the engine on PC
app/             Switch app: for now a minimal .nro that links core and shows the version
data/signatures/ service signatures, written by us
content/lessons/ lessons in Markdown, one folder per language
resources/i18n/  interface strings, one folder per language (borealis layout)
brand/           visual identity: logo, mascot, icons, fonts, colours (see brand/BRAND.md)
tests/           unit, integration (loopback only) and fuzz tests
docs/            design notes, decisions, translation and signature guides
tools/           checkers for translations and colour tokens, .nro asset reader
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
