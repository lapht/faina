# USB spike test (#16)

Can Faina act as a USB keyboard? This card tests the separate build **Faina USB spike**
(pre-release `usb-spike-1`), not the Faina app. Record the results in
[#16](https://github.com/lapht/faina/issues/16): step numbers, OK or not, the numbers
the screen shows (enumeration time, codes). No serial numbers, computer names or
screenshots of your desktop.

Steps come in blocks of five. About 30 minutes for both computers.

> **Result of usb-spike-1 (2026-12-25):** blocks 0-4 passed with a Mac; the log was not
> found (fixed in the source since: decision 0030). Block 5 (Windows or Linux) was not
> run: **not verified**, see [#104](https://github.com/lapht/faina/issues/104) to help.

The only text the spike types is `faina usb test 123`, with no Enter, and only after
you press A and a 3-second countdown. Any button stops it.

**What you need:** the console (Switch Lite, firmware 20.0.1, Atmosphère 1.9.0, or note
yours), a **data** USB-C cable (a charge-only cable shows "Waiting for a computer"
forever), the Mac, and a second computer with Windows or Linux for block 5. Unplug other
USB devices from the console. If you use a USB install or MTP sysmodule, note its name.

## 0. Prepare (5 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 0.1 | From the [pre-release](https://github.com/lapht/faina/releases/tag/usb-spike-1) download `faina-usb-spike-sd.zip` and `SHA256SUMS` into one folder; in Terminal: `shasum -a 256 --ignore-missing -c SHA256SUMS` | `faina-usb-spike-sd.zip: OK` | [ ] |
| 0.2 | Unzip at the root of the SD card | `sd:/switch/faina-usb-spike/faina-usb-spike.nro`; Faina itself is untouched | [ ] |
| 0.3 | On the Mac open **TextEdit**, a new document (Format, Make Plain Text) | An empty window, cursor in it | [ ] |
| 0.4 | Check the keyboard layout on the Mac (menu bar input menu): Italian or US are both fine | Note the layout | [ ] |
| 0.5 | Console: start a game **holding R**, open **Faina USB spike** in the Homebrew Menu | "Launch mode: application (from a game, holding R)", "Waiting for a computer", "Log: sdmc:/switch/faina-usb-spike/log.txt" | [ ] |

## 1. Enumerate and type on the Mac (5 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 1.1 | Connect the console's USB-C port to the Mac | Within a few seconds: "Keyboard ready", "Enumeration: N ms, speed ...". **Note N and the speed** | [ ] |
| 1.2 | If the Mac opens **Keyboard Setup Assistant**: close it (red button, or Quit). If it asks for a key next to Shift, Quit instead | Note whether it appeared. The console still says "Keyboard ready" | [ ] |
| 1.3 | Click into TextEdit, then press **A** on the console and do not touch it | Countdown 3, 2, 1, then `faina usb test 123` appears once, on one line, no new line after it | [ ] |
| 1.4 | Wait 5 s, then type a few letters with the Mac's own keyboard | No character repeats by itself; your letters appear normally (no stuck key) | [ ] |
| 1.5 | Console: **A** again | The same line once more; "Done: the line was typed once." | [ ] |

## 2. Stop (5 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 2.1 | Press **X** ("Speed: slow"), **A**, and after 3 or 4 characters press **B** | Typing stops at once: "Stopped (button): K of 18 characters typed.", "No key is held on the computer." Nothing repeats on the Mac | [ ] |
| 2.2 | **A**, and during the countdown press **B** | "Cancelled: nothing was typed."; nothing appears | [ ] |
| 2.3 | **A** (slow) and press **HOME** while it types; wait 5 s; go back to the spike | Typing stopped ("focus lost"); nothing repeats on the Mac while you are in HOME | [ ] |
| 2.4 | Press **+** to exit while "Keyboard ready" | The spike closes; the Mac's keyboard works normally; nothing repeats | [ ] |
| 2.5 | Start the spike again from the Homebrew Menu, cable still connected | "Keyboard ready" again; **note the enumeration time** | [ ] |

## 3. Cable, standby, sleep (8 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 3.1 | Slow speed, **A**, and **unplug the cable** in the middle of the line | Console: "Cable unplugged or the computer reset USB." (or a USB error with a code: note it). Mac: no character repeats | [ ] |
| 3.2 | Plug the cable back in | "Keyboard ready" again by itself; note the enumeration time | [ ] |
| 3.3 | With "Keyboard ready", press the **power button** (standby), wait 30 s, wake the console | Note the message and the USB state; within a few seconds "Keyboard ready" (if not, unplug and plug once and note it) | [ ] |
| 3.4 | Slow speed, **A**, and press the **power button** while it types; wake after 10 s | Typing stopped ("standby or pause" or a USB error); nothing repeats on the Mac | [ ] |
| 3.5 | With "Keyboard ready", put the **Mac** to sleep (Apple menu, Sleep), wait 30 s, wake it | Note the USB state shown (for example "suspended", then "configured"); "Keyboard ready" again, A types the line | [ ] |

## 4. Album, busy USB, log (7 min)

| # | Do | Expected | OK |
|---|---|---|---|
| 4.1 | Exit (+). Start the spike **from the album** (not from a game), cable connected | "Launch mode: library applet (from the album)". **Note** whether "Keyboard ready" comes or which error and code are shown (NXHID says this mode is not supported) | [ ] |
| 4.2 | If 4.1 says "Keyboard ready": **A** into TextEdit | Note whether the line is typed | [ ] |
| 4.3 | Only if you have a USB install or MTP sysmodule: enable it, reboot, start the spike from a game | A clear message ("Could not open usb:ds" or "Could not set up the USB keyboard") with a code; note the code and the sysmodule. Otherwise skip | [ ] |
| 4.4 | With "Keyboard ready", press **Y** | "USB starts" goes up by one; "Keyboard ready" again | [ ] |
| 4.5 | Exit, copy `sd:/switch/faina-usb-spike/log.txt` to the Mac and open it | Times, states and codes only: no serial number, no name. Paste the lines of this run into #16 | [ ] |

## 5. Second computer: Windows or Linux (5 min)

#16 needs two hosts. Use a Windows PC (Notepad) or a Linux PC (any text editor).

| # | Do | Expected | OK |
|---|---|---|---|
| 5.1 | Start the spike from a game, connect the cable to the second computer | "Keyboard ready"; note the system (for example "Windows 11", "Ubuntu 24.04") and the enumeration time | [ ] |
| 5.2 | Check that the system sees it. Windows: Device Manager, Keyboards, "HID Keyboard Device". Linux: `lsusb` | Windows: a new HID keyboard. Linux: a line with `1209:0001` (named "pid.codes Test PID" or "Faina USB spike") | [ ] |
| 5.3 | Click into the editor, **A** | `faina usb test 123` once, no new line | [ ] |
| 5.4 | Slow, **A**, **B** after a few characters; then slow, **A**, and unplug the cable mid-line | Both stop at once; no character repeats | [ ] |
| 5.5 | Plug in again, then **+** to exit | The computer's keyboard works normally; nothing repeats | [ ] |

## What to write in #16

- Console, firmware, Atmosphère; Mac model family and macOS version; the second system.
- Each step: OK or what happened. The enumeration times and speeds from 1.1, 2.5, 3.2, 5.1.
- Every code shown on screen, with the step.
- Whether Keyboard Setup Assistant appeared (1.2) and what 4.1 showed.

From these results a decision record says whether sending keys is feasible and under
which conditions (#16); #20 builds on it.
