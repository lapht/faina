# 0012 macOS CI is non-blocking

**Superseded by 0020** (macOS started by hand).

**Context.** Hosted macOS runners (`macos-15`) stayed queued for more than 30 minutes
several times and were then cancelled without starting, blocking every merge.

**Decision.**
- The macOS job still runs on every pull request and on `main`, on `macos-latest`
  (Apple Silicon, the pool with the most capacity), with a 20-minute timeout and
  `continue-on-error`.
- It is **not** a required check. Required checks on `main`: Linux (gcc), ASan + UBSan,
  Fuzz (smoke), Translations and signatures, Switch .nro, App (PC). (The mbedTLS 2.28
  job was removed by 0014; App (PC) was added with the interface, 0017.)
- macOS-specific code is small (`platform_posix.cpp`: `arc4random_buf`, `SO_NOSIGPIPE`,
  ICMP datagram sockets); a red macOS result is still investigated before a release.

Supersedes the "every job required" part of 0011.
