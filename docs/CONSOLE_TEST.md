# Console test

**Version to test: the newest release, now [v0.1.1](https://github.com/lapht/faina/releases/tag/v0.1.1).**
Results of an older version are not comparable: download the one you test.

**Last run.** v0.1.0-alpha.3, the same app as v0.1.0, passed on 2026-12-22 (Switch Lite,
firmware 20.0.1, Atmosphère 1.9.0; results in [#12](https://github.com/lapht/faina/issues/12)
and [#13](https://github.com/lapht/faina/issues/13)), after a first run of alpha.2.
Two steps differed from what is expected: 3.9, the scan carried on after sleep
([#75](https://github.com/lapht/faina/issues/75)), and 3.4, some device kinds were wrong
([#76](https://github.com/lapht/faina/issues/76)). Both are fixed in 0.1.1, tested on PC
only: **for v0.1.1 run section 10** and record it in
[#80](https://github.com/lapht/faina/issues/80); the rest only needs a start from a game
and from the album. For another console, run everything; section 9 only checks the
alpha.3 fixes.

About 35 minutes (the times per section add up to it). Test console:
Switch Lite, firmware 20.0.1, Atmosphère 1.9.0. Nothing here needs a firmware or
Atmosphère update.

Before you start (3 min):

- [ ] Download `faina-sd.zip` (or `faina.nro`) and `SHA256SUMS` from the release into the
      same folder and check the file. `--ignore-missing` skips the files you did not
      download:
      - Linux: `sha256sum --ignore-missing -c SHA256SUMS`
      - macOS: `shasum -a 256 --ignore-missing -c SHA256SUMS`

      The file you downloaded must say `OK`.
- [ ] Copy `switch/faina/faina.nro` from `faina-sd.zip` to the SD card (or `faina.nro` to
      `sd:/switch/faina/faina.nro`). See [Copying without an SD reader](#copying-without-an-sd-reader).
- [ ] Wi-Fi on, connected to your home network. Have the list of devices you know you
      have at hand (router, PCs, phones, TV, printer...).
- [ ] Start Faina **from a game, holding R** (full memory, 12 network sessions), unless
      a step says otherwise.

Files to collect at the end (section 7, **before** deleting the data in section 8),
from `sd:/switch/faina/`: `diagnostics/log.txt`, `diagnostics/report-*.json`,
`reports/scan-*.json`, `settings.json`, `progress.json`. The diagnostics report has no
SSID, MAC or IP address; the scan report **does** contain the addresses of your
devices: keep it for yourself, it is not published.

## 1. Start, exit, controls (3 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 1.1 | Start Faina from hbmenu (holding R on a game) | Faina icon in hbmenu; first-run notice with the mascot, in the console's language | [ ] |
| 1.2 | Tap A briefly | Nothing happens (it needs a hold) | [ ] |
| 1.3 | Hold A about 1 s; then repeat with a finger on the bar | Bar fills, home screen opens **at once** (it did not on alpha.2, #64). B on home does not go back to the notice. (Touch: try on the second start after "delete my data") | [ ] |
| 1.4 | Move with D-pad and left stick; tap a menu row with the finger | Amber selection follows; tapping opens the screen | [ ] |
| 1.5 | B to go back, + on home | Back works everywhere; + exits to hbmenu cleanly | [ ] |
| 1.6 | Start again; home bottom bar | Shows your address/prefix and gateway, "Level 1" | [ ] |
| 1.7 | Settings: language → Italiano/English → restart | Every screen in the chosen language after restart; long texts wrap, nothing cut | [ ] |

## 2. Network diagnostics (5 min): the important part

Open **Diagnostics** and run the first five tests one by one (A). After each, note the
status and the code. Results stay on the Diagnostics screen until Faina closes, even if
you leave it.

| # | Test | Expected | OK |
|---|---|---|---|
| 2.1 | Network | **Works**: console address, prefix and gateway match the engine's network; launch "full memory", 12 BSD sessions | [ ] |
| 2.2 | TCP connections (target: gateway) | **Works** needs at least one *open* port (80 or 443 on most routers), at least one of ports 1 and 9 *closed* (refused, SO_ERROR 111 = ECONNREFUSED) and none of them open, and 192.0.2.1 *filtered* (timeout). Each open port also gets a "getpeername()" line: note what it says. If the router drops ports 1 and 9 instead of refusing them, the result is **Inconclusive**: press X, choose a PC or NAS on your network as target, run it again | [ ] |
| 2.3 | Ping | **Works** (reply in a few ms) or **Inconclusive** if the router ignores ping. *Failed* with an errno means the ICMP socket did not open: note the code | [ ] |
| 2.4 | mDNS and SSDP | **Works**: "sent 1" for both. Answers are a bonus (0 is not an error) | [ ] |
| 2.5 | TLS and clock (gateway:443; X to choose another device with HTTPS) | **Works**: Mbed TLS 3.6.8, clock plausible, handshake OK with version and cipher. With a wrong console date it is **Inconclusive** and a line says to correct date and time in the console's settings (#70). Self-signed is normal at home. Many routers have no HTTPS: a connection error on 443 is not a fault. Press X and choose a device that answers on 443 (NAS, printer, a PC with a web server) | [ ] |
| 2.6 | Y: save report | Message with the path `sdmc:/switch/faina/diagnostics/report-....json` | [ ] |

> **If 2.2 says "Failed" (closed ports look open, or an error code): press Y to save
> the report, then stop here.** Go to section 7, copy the files and send
> `diagnostics/log.txt` and the report. The scan would not be reliable: every port could
> look open.

## 3. Scan your home network (8 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 3.1 | Home → Scan the network → Start | Confirmation with your network (e.g. /24, 254 addresses) and pace | [ ] |
| 3.2 | Watch the scan | The faina runs, counter and steps advance; the interface never freezes (D-pad still moves) | [ ] |
| 3.3 | Wait for the end (1-4 minutes on a /24) | "Scan complete"; devices listed with icon, address, ports, a tone with icon and word | [ ] |
| 3.4 | Compare with your list | Fill the table below. Phones may be missing (they often answer nothing) | [ ] |
| 3.5 | Open the router and one device with findings | Study mode: what we saw, how sure, why, fix, mascot line, lesson link | [ ] |
| 3.6 | Y on the scan screen | Report saved in `reports/` | [ ] |
| 3.7 | Start another scan, press X after a few seconds | Stops within 1-2 s, "Scan stopped", partial results | [ ] |
| 3.8 | Start a scan, then turn Wi-Fi off (HOME → airplane mode, back to Faina) | The scan stops without hanging. Either "The network disappeared" or "The console went to sleep" is right: HOME can suspend the app. No crash | [ ] |
| 3.9 | Start a scan, press the power button, wake the console | "The console went to sleep": scan stopped, app still responsive, plus a line saying what noticed it (see 10.1). In 0.1.0 the scan carried on instead (#75) | [ ] |
| 3.10 | Start a scan and close Faina with HOME → close | Closes without hanging | [ ] |

Table for 3.4 (it also answers [#13](https://github.com/lapht/faina/issues/13)). Only
numbers and generic kinds of device: no names, addresses or brands.

| Kind of device | Expected | Found | Missing | Unexpected | Note (asleep, isolated, blocks ping...) |
|---|---|---|---|---|---|
| Router | | | | | |
| Computer | | | | | |
| Phone or tablet | | | | | |
| TV or media player | | | | | |
| Printer | | | | | |
| NAS | | | | | |
| Other | | | | | |
| **Total** | | | | | |

## 4. Lessons and language (3 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 4.1 | Academy → a lesson; scroll with D-pad and finger | Text readable at arm's length (Lite screen), scrolls | [ ] |
| 4.2 | Y → quiz; answer one right, one wrong | Green/red feedback with explanation and source; A goes to the next question; final score; level/XP updated on home | [ ] |
| 4.3 | Challenges → "The postcard" → Open tool → Copy the result (X) → B → Answer | The keyboard opens with the flag; flag accepted; B: the list says "Solved" at once; still solved after restart | [ ] |
| 4.4 | Toolbox → Hash → A, type "faina" with the console keyboard | SHA-256 `1126371e49d03a87…eeb12f34` (64 hex characters) | [ ] |

## 5. Started from the album (2 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 5.1 | Close, start hbmenu from the album, start Faina | Starts; Settings → About says "applet mode" | [ ] |
| 5.2 | Diagnostics → Network; then Diagnostics → System; then Scan the network | 2 BSD sessions; System shows the heap (free of size). The scan starts (slower) or says "not enough memory" with free and needed MB that match System; never a crash | [ ] |

## 6. Last: NFC, Bluetooth, USB, raw sockets (3 min)

Each asks for confirmation first. They are read-only.

| # | Test | Expected | OK |
|---|---|---|---|
| 6.1 | Raw sockets (no scan running) | Result per protocol (ICMP/TCP/UDP/255), then "Back on bsd:u: ok". **Then re-run TCP (2.2)**: must still work | [ ] |
| 6.2 | NFC: run, hold an amiibo or NFC card on the right stick area within 10 s | Tag type and protocol; "NDEF not read" note. Without a tag: Inconclusive | [ ] |
| 6.3 | Bluetooth LE | "Not implemented" with the reason; service result ok or a code | [ ] |
| 6.4 | USB | Service ok/code, number of interfaces | [ ] |
| 6.5 | System | Firmware 20.0.1, Atmosphère 1.9.0; launch mode in words ("full memory", not "application", #66); process memory and a "Heap: N MB free of M MB" line (#63): note the numbers | [ ] |
| 6.6 | Y: save the report again | New report file | [ ] |

## 7. Copy the files (3 min)

Close Faina first. Copy the files listed at the top from `sd:/switch/faina/` to the
computer: with an SD reader, or as in [Copying without an SD reader](#copying-without-an-sd-reader).
Check that they open on the computer before going on: the next step deletes them.

| # | Do | Expected | OK |
|---|---|---|---|
| 7.1 | Copy `diagnostics/` and `reports/` folders, `settings.json`, `progress.json` | Files on the computer, readable | [ ] |

## 8. Data (1 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 8.1 | Settings → Delete my data → confirm, restart | First-run notice again; `sd:/switch/faina/` has no settings/progress/reports | [ ] |

When done: send the files you copied in section 7 (not `reports/scan-*.json`, which has
your addresses), the table of 3.4 and anything that looked wrong (a photo of the screen
helps).

## 9. Checks for the alpha.3 fixes (5 min)

It is at the end so the other step numbers stay those of #12. It passed on alpha.3;
run it again only when one of these screens changes. Each row checks one fix; note anything
that differs.

| # | Do | Expected | OK |
|---|---|---|---|
| 9.1 | (#64) Settings → Delete my data → restart; hold A on the notice; then restart and accept with a finger on the bar | Home screen opens each time without restarting; B on home stays on home | [ ] |
| 9.2 | (#65) Academy → a lesson you have not read → B | The list says "Read" at once; Y quiz → finish → B twice: score in the list, XP on home without leaving and coming back | [ ] |
| 9.3 | (#67) Academy → "Subnets and CIDR", "TLS versions", "HTTP security headers"; "Port scanning" and "Service identification" | Tables with header and columns; code lines in a monospaced box, one command per line; numbered steps 1, 2, 3. Nothing cut at the right edge. Also in the other language | [ ] |
| 9.4 | (#68) A quiz: answer with A, then A again; hold A on a new question | The second A shows the next question, not answered; holding A answers once and does not skip | [ ] |
| 9.5 | (#69) Toolbox → each tool: type something, then X; also tap "Copy" in the bottom bar and the "Copy the result" row | A message says what was copied; JWT and Subnet ask which value | [ ] |
| 9.6 | (#69) Challenges → "The guest token" → Open tool → Copy → choose "flag" → B → Answer | The keyboard opens with the flag; accepted | [ ] |

## 10. Checks for the 0.1.1 fixes (8 min)

Record the results in [#80](https://github.com/lapht/faina/issues/80). Start from a game
(holding R), Wi-Fi on.

| # | Do | Expected | OK |
|---|---|---|---|
| 10.1 | (#75) Start a scan, press the power button after about 10 s, wait about 30 s, wake the console | Scan *Interrupted*: "The console went to sleep" and one more line: "Noticed by the system message on wake-up" or "Noticed by a jump of the clocks". **Note which one.** App responsive; Y saves the partial result | [ ] |
| 10.2 | (#75) Start a scan, press HOME, wait about 30 s, go back to Faina | Note whether the scan went on or stopped as *Interrupted* (both are acceptable: if HOME pauses the app, its connections were frozen too). No crash | [ ] |
| 10.3 | (#75) Start a scan and let it finish without touching anything | "Scan complete": a normal scan is not stopped as "went to sleep" | [ ] |
| 10.4 | (#76) Run two scans in a row; compare the kind of the NAS (if you have one) | The same kind both times: NAS | [ ] |
| 10.5 | (#76) Look at computers that announce AirPlay (Macs) and at TVs/speakers | Macs are computers, not "TV or speaker"; real TVs and speakers still are | [ ] |
| 10.6 | Close Faina, start it from the album, Scan the network | Starts and completes (slower), as in 5.2 | [ ] |

## Copying without an SD reader

If you boot through hekate, it can show the SD card to a computer over USB (USB Mass
Storage). Menu path and messages as in the hekate source (Nyx `gui.c` and
`gui_tools.c`):

1. Reboot into hekate. In Nyx: **Tools → USB Tools → SD Card**.
2. Connect the console to the computer with a USB-C data cable. The SD card appears as a
   drive.
3. Copy the files.
4. **Eject the drive on the computer** (Finder: eject; Windows: "Safely remove"; Linux:
   `umount` or eject in the file manager). Hekate says: "To end it, safely eject from
   inside the OS. DO NOT remove the cable!". Unplug the cable only after the eject.
5. Back in hekate, boot Atmosphère again.

Alternatively an FTP server homebrew works too; this guide does not cover one.
