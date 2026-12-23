---
title: Frequently asked questions
description: What Faina can and cannot do, how it differs from nmap, privacy, legal use and risks.
---

## What can Faina do?

Find devices on your network (ICMP echo, TCP, mDNS, SSDP), check common TCP ports with
normal connections, identify services with its own signatures, check HTTP security
headers and redirects, and TLS versions and certificates. Each result comes with the
evidence, how reliable it is, why it matters and how to fix it. It also has 13 lessons
with quizzes, an offline toolbox, 5 offline challenges and diagnostics of the console's
network stack.

## What can it not do?

- **IPv4 only**: no IPv6.
- **No UDP port scan, no ARP scan, no SYN scan.** Faina uses normal TCP connections
  (*connect scan*): ordinary apps on the Switch cannot send raw TCP packets. mDNS and
  SSDP are single multicast queries, not a UDP scan.
- **At most 1024 addresses** by default. In the app, a larger network is narrowed to
  the console's /24; `faina-cli` accepts `--max-hosts` up to 65536.
- **No certificate revocation check** (no OCSP or CRL): a revoked certificate is not
  reported.
- **NFC and Bluetooth are diagnostics only**: NFC tag content (NDEF) is not read and
  there is no Bluetooth scan, because the console offers no safe, documented way for
  homebrew to do it.
- No vulnerability (CVE) matching, no exploits, no password tests.

What comes later is on the [roadmap](https://github.com/lapht/faina/issues/56).

## How is it different from nmap?

nmap is a professional scanner with many techniques (SYN, UDP, OS detection, scripts).
Faina does much less, on purpose: a few safe checks, at a slow pace, and an explanation
for every result. It does not use nmap's data files or anything derived from them;
signatures are written from RFCs and protocol documentation. To go further, nmap is the
next step.

## Does Faina collect data?

No telemetry, no accounts. Faina contacts the Internet only when you ask it to (for
example, a TLS check on a public site). Everything it saves stays in
`sdmc:/switch/faina/` on your card. This site has no trackers, cookies or third-party
fonts.

## Is it legal?

Scanning networks you own, or that you have written permission to test, is the
intended use. Scanning other people's networks may be illegal where you live, and is
noisy: intrusion detection notices it. Faina has no exploits, password guessing, flooding
or evasion. It contains no Nintendo software, keys or firmware, and links to none.

## What are the risks?

- Running homebrew can get the console banned from Nintendo's online services. No method
  is guaranteed safe.
- A scan generates traffic that other devices and their owners may notice.
- Saved scan reports and cases contain the addresses of your devices: do not publish
  them. Cases are plain files on the SD card, not encrypted.
- Faina 0.1.0 is tested on one console (a Switch Lite with firmware 20.0.1 and
  Atmosphère 1.9.0); of the two fixes of 0.1.1, the sleep one is verified there too.
  Device kinds are guesses and can be wrong. The 0.2 pre-release ("Your network") was
  tested on the same console, except the guest Wi-Fi isolation test, which is not
  verified on hardware; its latest fixes are tested on PC.

## Is it made by Nintendo?

No. Faina is not affiliated with Nintendo. "Nintendo Switch" only says which console it
runs on.
