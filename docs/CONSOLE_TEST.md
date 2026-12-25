# Console test

**Versions to test: [v0.2.0](https://github.com/lapht/faina/releases/tag/v0.2.0)
(stable) and the pre-release [v0.3.0-alpha.2](https://github.com/lapht/faina/releases/tag/v0.3.0-alpha.2)
(USB Studio, section 13, [#102](https://github.com/lapht/faina/issues/102)).**
The [USB spike](USB_SPIKE_TEST.md) passed with a Mac on 2026-12-25 (#16, decision 0030);
Windows and Linux are not verified ([#104](https://github.com/lapht/faina/issues/104)).
Results of an older version are not comparable: download the one you test.
A guest Wi-Fi tester is especially welcome: section 11e is the only part never run on a
console ([#94](https://github.com/lapht/faina/issues/94)).

**Last run.** v0.2.0-alpha.2 on 2026-12-24 (Switch Lite, firmware 20.0.1, Atmosphère
1.9.0): section 12 passed (12.1-12.8), so 10.5 and 11.15 too. v0.2.0 is the same app.
Before that, v0.2.0-alpha.1 on 2026-12-23 ([#89](https://github.com/lapht/faina/issues/89),
[#80](https://github.com/lapht/faina/issues/80)): sections 10 and 11 passed except four
bugs, fixed in alpha.2 ([#92](https://github.com/lapht/faina/issues/92),
[#93](https://github.com/lapht/faina/issues/93), [#76](https://github.com/lapht/faina/issues/76));
the sleep fix of 0.1.1 ([#75](https://github.com/lapht/faina/issues/75)) is verified.
Steps 11.20-11.24 (guest Wi-Fi) were not run: the guest test is **not verified on
hardware** ([#94](https://github.com/lapht/faina/issues/94), help wanted). v0.1.0-alpha.3
(the same app as v0.1.0) passed on 2026-12-22 ([#12](https://github.com/lapht/faina/issues/12),
[#13](https://github.com/lapht/faina/issues/13)). For another console, run sections 1-8
and 11; sections 9, 10 and 12 only check the fixes of earlier pre-releases.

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

## 11. Checks for 0.2 "Your network" (v0.2.0-alpha.1, about 40 min)

Record the results in [#89](https://github.com/lapht/faina/issues/89) (no IPs, names, SSID,
MAC, serial numbers or open-port lists in the issue). Start from a game (holding R),
Wi-Fi on, home network. 0.2 adds **Your network** and **Cases** on the home screen.
Everything below builds for Switch and is tested on PC only.

### 11a. Cases on the SD card (5 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 11.1 | Scan the network; when it ends press Y, **Add to a case**, **New case** | "Added to the case" | [ ] |
| 11.2 | Home, **Cases**: open the case; on a finding press A and choose **Fixed** | The finding shows "Fixed"; the cases screen says cases are not encrypted | [ ] |
| 11.3 | **Add a note**: type a few words with the console keyboard | The note is listed; the keyboard opened and closed normally | [ ] |
| 11.4 | Scan again, Y, **Add to a case**, pick the same case; open it, **Compare the last two reports** | "What changed" opens; devices matched, uncertain matches labelled | [ ] |
| 11.5 | **Export as JSON and HTML** | Paths under `sdmc:/switch/faina/exports/`; open the HTML on a computer later (step 11.25) | [ ] |

### 11b. DNS from the network settings (5 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 11.6 | Your network, **DNS comparison** | "Network resolver" shows an address and "from the network settings" | [ ] |
| 11.7 | Compare with System Settings, Internet, the connection, DNS settings | Same primary DNS as the console uses (automatic: usually the router) | [ ] |
| 11.8 | **Names to check**: a name of your own network if you have one (or `router.lan`) and `example.com`; **Compare now** | Results within a few seconds; no crash | [ ] |
| 11.9 | **Second resolver**: a public one you choose (e.g. `9.9.9.9`), **Compare now** | A confirmation names the resolver and the names first; cancel sends nothing | [ ] |
| 11.10 | Confirm this time | Each name shows both answers; "A name that does not exist" says NXDOMAIN or flags the resolver | [ ] |

### 11c. UPnP, devices and certificates from a game (8 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 11.11 | Your network, **UPnP port mappings**, **Ask the router** | One of: mappings listed (even empty), refused, not supported, no UPnP router. Never "no open ports" for the last three | [ ] |
| 11.12 | If listed: open a mapping | Description, lease, "behind it in the last scan"; text says forwarded is not reachable | [ ] |
| 11.13 | **What your devices reveal**, **Listen to the network** | Devices with categories; values on screen; "not from the Internet" in the text | [ ] |
| 11.14 | **Save to a case** for both, then open the case's tool results | Saved; in the case, personal values read "hidden (N characters)" | [ ] |
| 11.15 | **Trust ledger**, **Follow from the last scan** (if the scan found HTTPS), then **Check now** | Followed; the check ends with no change (same certificate) | [ ] |

### 11d. The same from the album (5 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 11.16 | Close Faina, start it **from the album**; Your network, UPnP, **Ask the router** | Same result as 11.11 (slower is fine) | [ ] |
| 11.17 | **What your devices reveal**, **Listen** | Completes; no "out of memory", no crash | [ ] |
| 11.18 | **DNS comparison**, **Compare now** | Completes | [ ] |
| 11.19 | Diagnostics, System | Note free heap in the issue (from the album) | [ ] |

### 11e. Guest network: Wi-Fi change, sleep and closing (10 min)

Needs a guest Wi-Fi on the router. Start from a game again. **Not run yet: the guest test
is not verified on hardware** ([#94](https://github.com/lapht/faina/issues/94), help wanted).

| # | Do | Expected | OK |
|---|---|---|---|
| 11.20 | Your network, **Guest Wi-Fi isolation**: keep the router's admin page, add one service from the scan, **Check them and save** | "Step 2 of 3": connect to the guest network | [ ] |
| 11.21 | Close Faina (HOME, X). In System Settings connect to the **guest** network. Start Faina, open the guest test | Still "Step 2 of 3" with the saved references (no SSID shown anywhere) | [ ] |
| 11.22 | Press the power button, wait 30 s, wake the console; **I am on the guest network: test now** | A result: reachable (not isolated), not reachable in this test, or inconclusive with a reason | [ ] |
| 11.23 | Still on the guest network: start the test, and during the checks switch Wi-Fi back to the main network in System Settings | "The network changed while Faina was checking", nothing recorded; or the test finished before the switch | [ ] |
| 11.24 | On the main network: **Back on the main network: confirm** | References answer again; a reference that does not changes the verdict to inconclusive | [ ] |

### 11f. Files and data (5 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 11.25 | Copy `cases/`, `exports/` and `guest-test.json` from `sdmc:/switch/faina/` to a computer (keep them private: they contain addresses) | The HTML export opens in a browser and shows no script or broken text | [ ] |
| 11.26 | Cases, X **Delete all** | Cases gone; the trust ledger and the guest test are still there | [ ] |
| 11.27 | Settings, **Delete all data** | Restart Faina: notice again, no cases, no ledger, guest test at step 1 | [ ] |

## 12. Checks for the v0.2.0-alpha.2 fixes (10 min)

**Passed on 2026-12-24** (Switch Lite, firmware 20.0.1, Atmosphère 1.9.0): 12.1-12.8.

Record the results in [#89](https://github.com/lapht/faina/issues/89) (no IPs, names,
SSID, MAC, serial numbers or open-port lists). Start from a game (holding R), Wi-Fi on,
home network. Start with a scan that completes, then:

| # | Do | Expected | OK |
|---|---|---|---|
| 12.1 | (#92) Y, **Add to a case**, **New case**. Home, **Cases**: open the case, B. Open it again, press A on a report and cancel the menu with B, then B; repeat three times | Back on the list every time, the case still selected; no crash | [ ] |
| 12.2 | (#92) In the case: A on a finding, choose a status; **Compare the last two reports** (after a second scan added to it) and B; then B to the list | Status shown; back on the case and the list; no crash | [ ] |
| 12.3 | (#92) Cases, X **Delete all**, confirm, then OK on the message; move up and down | "All cases deleted.", the list is empty; no crash | [ ] |
| 12.4 | (#76) Look at a Mac that announces AirPlay (and, if you have them, an Apple TV or a HomePod) | The Mac is a computer; Apple TV and HomePod are "TV or speaker". Other TVs as before | [ ] |
| 12.5 | (#93) Your network, **Trust ledger**, **Follow from the last scan** | The router's HTTPS is listed. If it says "no certificate in the scan": choose it and **note the reason** shown (it names the error and its details), then **Follow and check** | [ ] |
| 12.6 | (#93) Scan screen: open the router, go to its HTTPS service | Under "Certificate": the subject and issuer, or why the scan has none (note it) | [ ] |
| 12.7 | (#92) Trust ledger: A on a followed service, B; **Check now** and while it runs A on a service ("A check is running"), wait for the end, close the messages | No crash; the list is usable after each message | [ ] |
| 12.8 | (#92) Your network, **Guest Wi-Fi isolation**: **Add from the last scan** (pick one), A on a reference to remove it, the lesson and B | The added reference stays after the menu; no crash (the test itself is #94) | [ ] |

If 12.5 still finds no certificate, the exported report (`reports/scan-*.json`, keep it
private) has `tls[].certificate.error_detail` and `certificate_attempts`: copy only those
two values into the issue.

## 13. USB Studio (v0.3.0-alpha.2, about 40 min)

Record the results in [#102](https://github.com/lapht/faina/issues/102) (no computer
names, serial numbers or screenshots of your desktop). The studio builds for Switch and
is tested on PC only. The USB spike passed with a Mac (decision 0030), so sending is
feasible; **the app's sending is not verified on a console yet**, and Windows and Linux
are not verified at all ([#104](https://github.com/lapht/faina/issues/104)). A Mac is
enough for this section; if you also have Windows or Linux, repeat 13.16-13.20 there
and write the results in #104.

You need a computer with a text editor open (TextEdit in plain text, Notepad, gedit), a
USB-C **data** cable, and nothing else plugged into the console. Note the macOS version
(Apple menu, About This Mac) and whether Keyboard Setup Assistant appears at 13.12.

### 13a. Library and simulator, no cable (8 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 13.1 | Start from a game (holding R). Home, **USB Studio** | Three examples under "Safe Lab", "No scripts of yours yet"; the header shows the layout | [ ] |
| 13.2 | **Computer keyboard layout**: choose the one of your computer (Italian or English US) | The header shows it; it stays after closing Faina | [ ] |
| 13.3 | Open **Hello in a text editor**, **Simulate**, A | The keys appear line by line; "A computer set to ... would receive" shows the two lines | [ ] |
| 13.4 | Back, open **Same keys, other characters**, Simulate with R (to the end); then change the layout and simulate again | The received text differs between the layouts for `y z @ # [ ] / -` and quotes | [ ] |
| 13.5 | Open **Speed gives a script away**, Simulate, A; press Y (Stop) in the middle | "Stopped by you"; the received text ends where it stopped | [ ] |

### 13b. Editor, touch and buttons (8 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 13.6 | In an example, **Duplicate into My scripts** | "Saved as ..."; the copy opens and can be changed | [ ] |
| 13.7 | X (Add): **Type text**, write a few words with the console keyboard | A new line `TYPE ...` under the focused one; header "Saved" | [ ] |
| 13.8 | Y (Menu): Move up, Duplicate line, Delete line, Undo, Redo, Search, Go to line; then with touch only: tap a line, tap the hints | Each works; no crash; the list stays usable | [ ] |
| 13.9 | Edit a line to `FOO bar`; then to `TYPE é` with the English (US) layout | The line shows "unknown command"; then "cannot be typed with the en-US layout"; Simulate says to fix the errors first | [ ] |
| 13.10 | Close Faina (HOME, X), start it again, open the script | The last change is there (autosave) | [ ] |

### 13c. Connect, never on its own (5 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 13.11 | With the cable plugged into the computer, open an example and **Send to a computer (USB)** | "USB keyboard: off": nothing opens, nothing is typed by connecting the cable | [ ] |
| 13.12 | **Connect** | "Waiting for a computer", then "Keyboard ready" and "Recognised by the computer in N ms": **note N** (the spike took 413 ms). If Keyboard Setup Assistant opens on the Mac, Quit it and note it | [ ] |
| 13.13 | A (Run this script) **before** simulating it | "Simulate this script to the end with this layout first"; nothing is typed | [ ] |
| 13.14 | Back, Simulate it to the end (R), back, Send, Connect, Run | A confirmation with lines, seconds and layout; **Cancel** is selected | [ ] |
| 13.15 | Press A once (Cancel) | Nothing is typed | [ ] |

### 13d. Run and stop (8 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 13.16 | Click into the editor on the computer; Run, move to **Type it now**, A | The text of the example appears once, as simulated; "The run is complete. No key is held down." | [ ] |
| 13.17 | Run **Speed gives a script away**; press **any button** (try X or +) in the middle | It stops at once ("Stopped by you"); no character repeats on the computer | [ ] |
| 13.18 | Run it again and **tap STOP** on the screen | Stops at once | [ ] |
| 13.19 | Run it again and press **HOME** in the middle; wait 5 s; come back | "Stopped: you left Faina (HOME or a system screen)"; nothing repeats on the computer while you are in HOME | [ ] |
| 13.20 | Run it again and **unplug the cable** in the middle | "Stopped: the computer is gone"; nothing repeats; plug in again: "Keyboard ready" again | [ ] |

### 13e. Custom script, sleep, exit (6 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 13.21 | Your own script from 13.7 (only harmless text): simulate, Send, Connect, Run | First an explanation of custom scripts ("I understand"), then the confirmation; the text is typed | [ ] |
| 13.22 | Run again: the explanation does not come back, the confirmation does | As described | [ ] |
| 13.23 | Run the speed example and press the **power button** (sleep); wake after 10 s | "Stopped: the console was asleep" (or "Stopped: you left Faina", note which); nothing repeats on the computer | [ ] |
| 13.24 | "Keyboard ready", then leave the screen with B | The computer loses the keyboard (it disappears from the system) | [ ] |
| 13.25 | Send, Connect, "Keyboard ready"; close Faina (HOME, X) | The computer loses the keyboard; its own keyboard works normally; nothing repeats | [ ] |

### 13f. Started from the album (5 min)

In the spike the album worked too (no log). Here the app is checked in that mode.
Start Faina from the **album** (not from a game), cable connected.

| # | Do | Expected | OK |
|---|---|---|---|
| 13.26 | USB Studio, an example, Simulate to the end, Send, **Connect** | "Keyboard ready" and N ms (**note N**); or "Started from the album: the USB keyboard could not be set up" with a code: **note the code** and skip to the end | [ ] |
| 13.27 | Run, **Type it now** | The text appears once, as simulated | [ ] |
| 13.28 | Run the speed example; press **any button** in the middle | "Stopped by you"; nothing repeats | [ ] |
| 13.29 | Run it again and press **HOME** in the middle; wait 5 s; come back | Note what it shows; **nothing may repeat on the computer** (in the album the console may pause Faina behind HOME: if a key repeats, unplug the cable and write it in #102 as a bug) | [ ] |
| 13.30 | Leave the screen with B, then close Faina | The computer loses the keyboard; nothing repeats | [ ] |

Then copy `sdmc:/switch/faina/scripts/` to the computer: the scripts are plain text
files. Settings, **Delete my data** removes them too.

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
