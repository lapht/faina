# 0007 Discovery without raw sockets

**Context.** On Switch, `bsd:u` refuses `SOCK_RAW` except `(AF_INET, SOCK_RAW, IPPROTO_ICMP)`
(switchbrew, Sockets services). ARP scans and SYN scans are therefore impossible.

**Decision.** Four methods, in this order: ICMP echo sweep, mDNS, SSDP, then TCP connect
probes (ports 80, 443, 22, 445, 8080) for the hosts still unknown. A refused connection
counts as "alive".
- mDNS: one query for `_services._dns-sd._udp.local` with the QU bit, sent from an
  ephemeral port, so responders answer by unicast (RFC 6762 sections 5.4 and 6.7). No
  multicast group join is needed.
- SSDP: one `M-SEARCH` (`ssdp:all`, `MX: 1`); answers are unicast.
- Raw ICMP replies may include the IPv4 header; the parser detects it (version nibble 4).

**Platform layer.** `Platform` isolates ICMP socket type (Linux/macOS datagram "ping
sockets" vs raw), interface enumeration (getifaddrs vs nifm), clocks and randomness.
Everything else uses non-blocking BSD sockets and `poll`, which libnx implements.
`fcntl` is only ever called as `F_SETFL, O_NONBLOCK` (libnx: `F_GETFL` uses a
non-whitelisted ioctl). `socketpair` is unavailable, so cancellation polls a flag at
least every 50 ms instead of using a wake-up pipe.
