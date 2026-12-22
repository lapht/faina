# 0008 Targets, limits and pace

- Default target: the local network of the first private interface. If it is larger
  than the limit, the /24 around the device's address is used (with a note).
- Local means loopback, RFC 1918 and link-local. CGNAT space (100.64.0.0/10) and
  everything else need explicit authorization (`--i-am-authorized` in the CLI).
  Multicast, 0.0.0.0/8 and 240.0.0.0/4 are always refused.
- Network size limit: 1024 addresses by default, at most 65536.
- Pace: scans keep 8 connections in flight and wait 10 ms between new ones;
  identification 4 in flight; TLS probing 2. All configurable.
