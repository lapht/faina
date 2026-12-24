# How BadUSB works and how to stop it

**What it is.** A computer trusts a keyboard completely. Whatever a keyboard types, the
computer treats as if you typed it: it can open a terminal, run a command, change a
setting. "BadUSB" is the name for a device that claims to be a keyboard (or another
trusted kind of device) and types things nobody asked for.

**How a device says what it is.** When you plug in a USB device, the computer asks it to
describe itself (enumeration). The device answers with descriptors: "I am a keyboard
(HID class), these are my keys". The computer believes the answer. Nothing in USB proves
that a small flash drive is really a flash drive: its chip can answer "keyboard" just as
easily. Faina's USB Studio does exactly this, in the open: it tells the computer it is a
keyboard and types a script you can read first.

**What you would notice.**

- Speed: text appears far faster and more evenly than anyone types.
- Windows opening by themselves, a terminal or the run box for a moment.
- A new keyboard in the system: Windows installs a "HID Keyboard Device"; macOS may open
  Keyboard Setup Assistant for a keyboard it does not know; on Linux `lsusb` lists it.
- Caps Lock or other keyboard lights changing on their own.

**Try it.** Open the USB Studio, pick the example "Speed gives a script away" and
simulate it: no cable needed. The simulator shows each key, its line and its time, and
what a computer with the chosen layout would receive.

**Defend.**

1. **Lock the screen when you walk away** (Windows: Win+L; macOS: Control-Command-Q;
   Linux: Super+L in most desktops). Keys typed at the lock screen only reach the
   password field. *Does not cover:* a computer left unlocked for a minute.
2. **Do not plug in devices you do not know**, including "found" flash drives and
   chargers with data lines. *Does not cover:* a trusted device that was tampered with.
3. **Use a standard account, not an administrator**, for everyday work. Typed commands
   get only your rights, and system changes ask for a password. *Does not cover:* your own
   files and anything your account can do.
4. **macOS laptops with Apple silicon: ask before new accessories connect.** System
   Settings, Privacy & Security, "Allow accessories to connect": "Ask for new
   accessories". A locked Mac must be unlocked before an accessory is allowed.
   *Does not cover:* desktop Macs, where the setting does not exist, and a device you allow.
5. **Windows in an organization: device installation policies.** Group Policy (System,
   Device Installation, Device Installation Restrictions) can allow only listed devices.
   *Does not cover:* a device that copies the identifiers of an allowed keyboard.
6. **Linux: USBGuard.** It blocks devices that match no rule;
   `usbguard generate-policy` allows the ones connected now. *Does not cover:* a device
   that copies an allowed one; rules must be kept up to date.

None of these makes a computer safe against a keyboard you plugged in yourself on an
unlocked screen. That is why Faina simulates first, asks before every run, and stops at
once when you press the stop button.

**Sources.** Apple, "Allow USB and other accessories to connect to your Mac"
(support.apple.com/102282); Microsoft, "Manage device installation with Group Policy"
(learn.microsoft.com); Red Hat, "Using USBGuard" (RHEL Security Guide) and the
usbguard-rules.conf(5) manual; USB Implementers Forum, "Device Class Definition for HID
1.11".

> *Faina's note:* "A keyboard never says 'trust me'. It doesn't need to."
