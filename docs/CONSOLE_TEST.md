# Console test (v0.1.0-alpha)

An evening, 15-20 minutes, in this order. Test console: Switch Lite, firmware 20.0.1,
Atmosphère 1.9.0. Nothing here needs a firmware or Atmosphère update.

Before you start:

- [ ] Copy `switch/faina/faina.nro` from `faina-sd.zip` to the SD card (or `faina.nro` to
      `sd:/switch/faina/faina.nro`). Check it first: `sha256sum -c SHA256SUMS`.
- [ ] Wi-Fi on, connected to your home network. Have the list of devices you know you
      have at hand (router, PCs, phones, TV, printer...).
- [ ] Start Faina **from a game, holding R** (full memory, 12 network sessions), unless
      a step says otherwise.

Files to collect at the end, from `sd:/switch/faina/`:
`diagnostics/log.txt`, `diagnostics/report-*.json`, `reports/scan-*.json`,
`settings.json`, `progress.json`. The diagnostics report has no SSID, MAC or IP
address; the scan report **does** contain the addresses of your devices: share it only
if you want to.

## 1. Start, exit, controls (3 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 1.1 | Start Faina from hbmenu (holding R on a game) | Faina icon in hbmenu; first-run notice with the mascot, in the console's language | [ ] |
| 1.2 | Tap A briefly | Nothing happens (it needs a hold) | [ ] |
| 1.3 | Hold A about 1 s; then repeat with a finger on the bar | Bar fills, home screen opens. (Touch: try on the second start after "delete my data") | [ ] |
| 1.4 | Move with D-pad and left stick; tap a menu row with the finger | Amber selection follows; tapping opens the screen | [ ] |
| 1.5 | B to go back, + on home | Back works everywhere; + exits to hbmenu cleanly | [ ] |
| 1.6 | Start again; home bottom bar | Shows your address/prefix and gateway, "Level 1" | [ ] |
| 1.7 | Settings: language → Italiano/English → restart | Every screen in the chosen language after restart; long texts wrap, nothing cut | [ ] |

## 2. Network diagnostics (5 min) — the important part

Open **Diagnostics** and run the first five tests one by one (A). After each, note the
status and the code.

| # | Test | Expected | OK |
|---|---|---|---|
| 2.1 | Network | **Works**: console address, prefix and gateway match the engine's network; launch "full memory", 12 BSD sessions | [ ] |
| 2.2 | TCP connections (target: gateway) | **Works**: at least one *open* port (80 or 443 on most routers), ports 1 and 9 *closed* with SO_ERROR 111 (ECONNREFUSED) or *timeout*, 192.0.2.1 *timeout* | [ ] |
| 2.3 | Ping | **Works** (reply in a few ms) or **Inconclusive** if the router ignores ping. *Failed* with an errno means the ICMP socket did not open: note the code | [ ] |
| 2.4 | mDNS and SSDP | **Works**: "sent 1" for both. Answers are a bonus (0 is not an error) | [ ] |
| 2.5 | TLS and clock (gateway:443; X to choose another device with HTTPS) | **Works**: Mbed TLS 3.6.8, clock plausible, handshake OK with version and cipher. Self-signed is normal at home | [ ] |
| 2.6 | Y: save report | Message with the path `sdmc:/switch/faina/diagnostics/report-....json` | [ ] |

> **If 2.2 says "Failed" (closed ports look open, or an error code): stop here.**
> Send `diagnostics/log.txt` and the report. The scan would not be reliable: every
> port could look open.

## 3. Scan your home network (5 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 3.1 | Home → Scan the network → Start | Confirmation with your network (e.g. /24, 254 addresses) and pace | [ ] |
| 3.2 | Watch the scan | The faina runs, counter and steps advance; the interface never freezes (D-pad still moves) | [ ] |
| 3.3 | Wait for the end (1-4 minutes on a /24) | "Scan complete"; devices listed with icon, address, ports, a tone with icon and word | [ ] |
| 3.4 | Compare with your list | Write down devices **missing** and **unexpected**. Phones may be missing (they often answer nothing) | [ ] |
| 3.5 | Open the router and one device with findings | Study mode: what we saw, how sure, why, fix, mascot line, lesson link | [ ] |
| 3.6 | Y on the scan screen | Report saved in `reports/` | [ ] |
| 3.7 | Start another scan, press X after a few seconds | Stops within 1-2 s, "Scan stopped", partial results | [ ] |
| 3.8 | Start a scan, then turn Wi-Fi off (airplane mode) | "The network disappeared" within a few seconds, no crash | [ ] |
| 3.9 | Start a scan, press the power button, wake the console | "The console went to sleep": scan stopped, app still responsive | [ ] |
| 3.10 | Start a scan and close Faina with HOME → close | Closes without hanging | [ ] |

## 4. Lessons and language (3 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 4.1 | Academy → a lesson; scroll with D-pad and finger | Text readable at arm's length (Lite screen), scrolls | [ ] |
| 4.2 | Y → quiz; answer one right, one wrong | Green/red feedback with explanation and source; final score; level/XP updated on home | [ ] |
| 4.3 | Challenges → "The postcard" → Use in tool → copy the result → Answer | Flag accepted, "Solved" saved; still solved after restart | [ ] |
| 4.4 | Toolbox → Hash → A, type "faina" with the console keyboard | SHA-256 shown (`7b4b...` not needed: any hex string of 64 characters) | [ ] |

## 5. Started from the album (2 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 5.1 | Close, start hbmenu from the album, start Faina | Starts; Settings → About says "applet mode" | [ ] |
| 5.2 | Diagnostics → Network | 2 BSD sessions; scan still works (slower) or a clear "not enough memory" message, never a crash | [ ] |

## 6. Last: NFC, Bluetooth, USB, raw sockets (3 min)

Each asks for confirmation first. They are read-only.

| # | Test | Expected | OK |
|---|---|---|---|
| 6.1 | Raw sockets (no scan running) | Result per protocol (ICMP/TCP/UDP/255), then "Back on bsd:u: ok". **Then re-run TCP (2.2)**: must still work | [ ] |
| 6.2 | NFC: run, hold an amiibo or NFC card on the right stick area within 10 s | Tag type and protocol; "NDEF not read" note. Without a tag: Inconclusive | [ ] |
| 6.3 | Bluetooth LE | "Not implemented" with the reason; service result ok or a code | [ ] |
| 6.4 | USB | Service ok/code, number of interfaces | [ ] |
| 6.5 | System | Firmware 20.0.1, Atmosphère 1.9.0, memory | [ ] |
| 6.6 | Y: save the report again | New report file | [ ] |

## 7. Data

| # | Do | Expected | OK |
|---|---|---|---|
| 7.1 | Settings → Delete my data → confirm, restart | First-run notice again; `sd:/switch/faina/` has no settings/progress/reports | [ ] |

When done: send the files listed at the top, plus the notes of 3.4 and anything that
looked wrong (a photo of the screen helps).
