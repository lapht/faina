# Faina USB spike (#16)

**Result (2026-12-25, decision 0030):** sending is feasible. Run on a Switch Lite with a
Mac (blocks 0-4 of the test card); **Windows and Linux are not verified** (#104).

A separate test build that answers one question: can a homebrew app on a Switch Lite
act as a USB keyboard for a computer? It is **not part of the Faina app** and is never
in its releases. Everything in 0.3 that sends keys over USB (#20) depends on the result.

What it does:

- Registers a boot-compatible USB keyboard through `usb:ds` (Horizon 5.0.0+).
- Types one fixed, harmless line, `faina usb test 123` (no Enter), **only** after A
  and a 3-second countdown. Any button, HOME, standby, an unplugged cable or a USB
  error stops it at once.
- Sends a release after every key, an all-zero report when it stops or exits, and
  closes `usb:ds` on errors, which detaches the keyboard: the computer releases every
  key, so none stays pressed.
- Shows and logs (`sdmc:/switch/faina-usb-spike/log.txt`, synced to the card after
  every line; the screen shows how many lines it holds): launch mode, firmware and
  Atmosphère versions, USB states, time to enumerate, speed, result codes and the setup
  step that failed. No serial numbers (the device has none), no names, nothing about
  the computer.

Buttons: **A** type the line, **X** slow or normal speed (slow is about 11 s, to try a
stop mid-line), **Y** restart USB, **+** exit.

Test card: [`docs/USB_SPIKE_TEST.md`](../../docs/USB_SPIKE_TEST.md).

## Build

```sh
make -C spikes/usb-keyboard test      # key sequence on PC (cc)
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/src" -w /src devkitpro/devkita64:20260219 \
  make -C spikes/usb-keyboard SPIKE_VERSION=dev
```

CI: `.github/workflows/usb-spike.yml`. A `usb-spike-N` tag publishes a pre-release that
is never marked Latest; `release.yml` (the app) only handles `v*` tags and the website
only lists `v*` releases.

## License

`source/usb_keyboard.c` and `include/usb_keyboard.h` come from
[NXHID](https://github.com/hyln9/nxhid) (commit `6848084`), MIT License, Copyright (c)
2026 Yule Hou (`LICENSE.nxhid`), with small changes listed at the top of the file. The
rest is GPL-3.0-or-later like Faina. No code from ezBasic (no license file) is used.

The USB identity is the pid.codes test VID/PID `1209:0001`, meant for private testing
only.
