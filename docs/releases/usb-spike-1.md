# Faina USB spike 1 (test build, #16)

**A separate test build, not the Faina app and not a Faina release.** It answers one
question for 0.3 "USB Script Studio": can a homebrew app on a Switch Lite act as a USB
keyboard for a computer?

**Result (2026-12-25):** yes, on a Switch Lite (firmware 20.0.1, Atmosphère 1.9.0)
**with a Mac**: blocks 0-4 of the test card passed, no key stayed pressed, enumeration
413 ms; started from the album it worked too (observed, no log). **Windows and Linux are
not verified** ([#104](https://github.com/lapht/faina/issues/104), help wanted). The log
file was not found on the card; the source now syncs it after every line (decision
0030). This build is not updated: the app (v0.3.0-alpha.2) is what to test now.

The stable Faina is [v0.2.0](https://github.com/lapht/faina/releases/tag/v0.2.0).

## What it does

- Registers a USB keyboard through `usb:ds` (needs firmware 5.0.0 or newer).
- Types one fixed, harmless line, `faina usb test 123`, with no Enter, **only** after
  you press A and a 3-second countdown. Any button, HOME, standby, an unplugged cable
  or a USB error stops it at once; no key stays pressed (a release after every key, an
  all-zero report on stop and exit, and on errors the keyboard is detached).
- Shows and writes to `sd:/switch/faina-usb-spike/log.txt`: launch mode, firmware,
  USB state, time to enumerate, speed and result codes. No serial numbers, no names.

## Test

Follow [`docs/USB_SPIKE_TEST.md`](https://github.com/lapht/faina/blob/main/docs/USB_SPIKE_TEST.md)
and write the results in [#16](https://github.com/lapht/faina/issues/16). Start it from
a game holding R; the album is part of the test.

| File | What |
|---|---|
| `faina-usb-spike-sd.zip` | Unzip at the root of the SD card (`switch/faina-usb-spike/faina-usb-spike.nro`) |
| `faina-usb-spike.nro` | The test build alone |
| `SHA256SUMS` | `shasum -a 256 --ignore-missing -c SHA256SUMS` (macOS), `sha256sum --ignore-missing -c SHA256SUMS` (Linux) |

It does not touch Faina's files. To remove it, delete `sd:/switch/faina-usb-spike/`.

## Credits and license

The USB keyboard code comes from [NXHID](https://github.com/hyln9/nxhid) by Yule Hou
(MIT License), adapted. The rest is GPL-3.0-or-later. USB identity: the pid.codes test
VID/PID `1209:0001`, for private testing only.

Running homebrew can get a console banned from Nintendo's online services.
