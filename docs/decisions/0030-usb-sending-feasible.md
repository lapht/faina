# 0030 Sending keys over USB is feasible (spike #16)

**Context.** Everything in 0.3 that types on a computer (#20) depended on one question:
can a homebrew app on a Switch Lite act as a USB keyboard? The separate test build
`usb-spike-1` (`spikes/usb-keyboard/`, NXHID's `usb:ds` code) answered it. The test card
is `docs/USB_SPIKE_TEST.md`.

**Result.** Run by the maintainer on 2026-12-25: Switch Lite, firmware 20.0.1,
Atmosphère 1.9.0, usb-spike-1, one host: a Mac with macOS (version not noted).

| Block | Result |
|---|---|
| 0 Prepare | Passed |
| 1 Enumerate and type | Passed: the line was typed once, no key repeated |
| 2 Stop | Passed: button, countdown cancel, HOME while typing, exit (+), restart. Enumeration after a restart (2.5): **413 ms** |
| 3 Cable, standby, sleep | Passed: cable unplugged mid-line, plugged back, console standby (idle and while typing), Mac sleep |
| 4 Album, busy USB, log | 4.1, 4.2, 4.4: worked, **also started from the album**. 4.3 (MTP or install sysmodule): no detail reported. 4.5: the log file was **not found** on the card |
| 5 Second host (Windows or Linux) | **Not run** |

Not recorded: the USB speed, any result code, the macOS version, whether Keyboard
Setup Assistant appeared (1.2). No key stayed pressed on the host in any step.

The album result is the maintainer's observation **without a log**: there is no line
that shows the launch mode the spike detected or the time to enumerate in that mode.
NXHID documents the album as unsupported; on this console and firmware it worked.

**Decision.**
- Sending keys over USB is **feasible**, under these conditions:
  - the console is started from a game holding R (application mode); the album worked
    once, without a log, and is not blocked, but it is not the documented way;
  - `usb:ds` is free (no MTP or install sysmodule holding it; not tested);
  - **verified on a macOS host only**. Windows and Linux are **not verified**: #104
    (help wanted). Every text about USB says so.
- #16 is closed with the maintainer's approval, without the second host. #20 builds on
  the spike: the same NXHID code, the same identity (decision 0029), and the same ways
  to stop, now done by the runner thread itself (see below).
- 0.3 keeps sending over USB. It stays a pre-release until the maintainer has run
  `docs/CONSOLE_TEST.md` section 13 with the app.

**What #20 takes from the spike.**
- The spike stopped on focus loss and on a clock jump (standby) in its own loop, which
  never waited on drawing. The app did both on the UI thread (a borealis timer and the
  resume hook). Now `ScriptRunner` checks focus and the clocks itself, every
  millisecond while a run goes on, and stops with its own reasons (`focus_lost`,
  `sleep`); the UI and the resume hook stay as a second path.
- borealis sets `AppletFocusHandlingMode_NoSuspend`, like the spike, so USB keeps
  being serviced behind HOME and the release report goes out. In the album libnx cannot
  set a focus mode (it is for applications only), so HOME there is not verified.
- Starting from the album is not refused: the app tries, and only if `usb:ds` fails
  does it suggest starting from a game.

**The missing log.** The spike wrote each line with `fflush()`, which in libnx 4.12
passes the bytes to `fsFileWrite(..., FsWriteOption_None)`; only `fsync()` or `fclose()`
call `fsFileFlush()`. A session that did not end with `fclose()` (power off, SD card
removed, a crash, the console killed while closing) could leave the file empty or
missing. This is the likely cause; it is not confirmed (the cause could also be where
the card was looked at). The spike now calls `fsync()` after each line and shows on
screen how many lines are on the card, or why the log could not be opened. The app
never had the problem: `appendLineSynced` and `writeFileAtomic` (`app/logic/src/storage.cpp`)
already `fsync()` before closing. No new spike release is needed for 0.3.
