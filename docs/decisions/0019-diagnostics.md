# 0019 Diagnostics

Purpose: learn what the console really allows before building more features. Every
test starts only by hand, one at a time, and its screen says what it will do first.

- **Order.** Network, TCP, ping, mDNS/SSDP, TLS and clock (the five that the 0.1 scan
  depends on), then raw sockets, NFC, Bluetooth LE, USB, system.
- **TCP.** Probes common ports on the target (default: gateway), ports 1 and 9 (almost
  always closed) and `192.0.2.1:80` (TEST-NET-1, RFC 5737, never answers), and reports
  the state and `SO_ERROR` of each. If closed ports look open, the test fails: the scan
  would be wrong, and `docs/CONSOLE_TEST.md` says to stop there.
- **Raw sockets.** Only when no scan runs. Exits the app's `bsd:u` sockets, re-opens them
  on `bsd:s`, tries `SOCK_RAW` for ICMP, TCP, UDP and 255, then always re-initialises
  `bsd:u` with the start-up configuration (same numbers as borealis' `switch_wrapper.c`).
- **NFC.** `nfc:user`: state, readers, a 10-second wait for a tag, its type and protocol.
  Never writes. NDEF content is **not implemented**: libnx 4.12 exposes no NDEF read for
  the user NFC service (only MIFARE commands and pass-through), and guessing raw
  commands is not a safe, documented way.
- **Bluetooth LE.** Checks that `btm:u` answers. Passive scanning is **not implemented**:
  `btmuStartBleScanForGeneral` needs a filter parameter obtained by an id that libnx does
  not document, and a wrong one could disturb controllers.
- **USB.** `usb:hs` and a count of interfaces; nothing is opened, nothing emulated.
- **System.** Firmware (`setsysGetFirmwareVersion`), Atmosphère (spl config item 65000,
  Atmosphère `secmon_smc_info.cpp`), launch mode, memory.
- **Logging.** Before each step a line goes to `diagnostics/log.txt` and is flushed with
  `fsync`, so after a crash the last line shows where. Log and report pass through
  `redact()` (IPv4 → `<ip>`, MAC → `<mac>`); the report is
  `diagnostics/report-<UTC time>.json` and never contains SSIDs, MAC or IP addresses,
  serial numbers or tag content.
- Bluetooth, USB, NFC and raw sockets ask for confirmation before running.
