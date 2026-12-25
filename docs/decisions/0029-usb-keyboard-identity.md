# 0029 USB keyboard identity and the USB service (0.3)

**Context.** The USB Studio (#20) makes the console a USB keyboard through `usb:ds`.
The device must say what it is honestly, must not pretend to be a commercial keyboard,
and must not hold the USB service when it is not needed (MTP and install sysmodules use
it too). The spike (#16) tests the same code first on hardware.

**Decision.**
- The USB code is NXHID's `usb_keyboard.c` (MIT, `app/source/usb/LICENSE.nxhid`,
  `THIRD_PARTY.md`), the same as in the spike: a boot-compatible keyboard, one
  interface, one interrupt endpoint, LED output report.
- Identity: VID/PID `1209:0001`, the pid.codes test identity meant for private testing,
  manufacturer "Faina", product "Faina USB Studio" (the spike: "Faina USB spike"). No
  serial number string. pid.codes allocates free PIDs to open-source hardware projects;
  Faina may ask for one if the studio leaves pre-release, and records it here.
- `usb:ds` is opened only when the user presses Connect on the send screen, and closed
  when they leave it, disconnect, or the app exits. A USB reset or an unplugged cable
  opens a fresh session, as NXHID does.
- The runner thread services the device every millisecond and plays the run; the UI
  reads a snapshot. HOME (focus lost), sleep, leaving the screen and exit stop a run.

**Consequences.** Until the spike results arrive (#16) nothing about USB is verified on
a console. If the spike fails, the studio ships with the editor and the simulator only,
and the send screen says USB is not available.

**Update.** The spike result and what #20 changed after it are in decision 0030.
