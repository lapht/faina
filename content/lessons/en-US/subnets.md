# Subnets and CIDR

**What it is.** An IPv4 address has 32 bits. A **prefix** like `/24` says how many of them identify the network: `192.168.1.0/24` covers `192.168.1.0` to `192.168.1.255`, with 254 usable hosts (the first address names the network, the last is broadcast).

| Prefix | Netmask | Addresses |
|---|---|---|
| /24 | 255.255.255.0 | 256 |
| /22 | 255.255.252.0 | 1024 |
| /16 | 255.255.0.0 | 65536 |

**Private ranges** (RFC 1918) are for local networks and are not routed on the Internet: `10.0.0.0/8`, `172.16.0.0/12`, `192.168.0.0/16`. `100.64.0.0/10` belongs to providers (CGNAT): it is *not* yours even if your router shows it.

**Why it matters.** Knowing your range tells you what you may scan. Faina scans your local network by default, refuses public addresses unless you confirm you are authorized, and limits the network size.

**Try it.** `faina-cli tool subnet 192.168.1.77/26` or `faina-cli tool subnet 10.0.0.5 255.255.0.0`

> *Faina's note:* "Scanning your own subnet is homework. Scanning someone else's is a different kind of story."
