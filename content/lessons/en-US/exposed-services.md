# Exposed services

**What it is.** Some services are fine inside a network and dangerous outside it, or dangerous anywhere without authentication:

- **Remote desktop** (RDP 3389, VNC 5900): full control of a computer.
- **File sharing** (SMB 445): your documents.
- **Databases** (MySQL 3306, PostgreSQL 5432, Redis 6379, MongoDB 27017, Memcached 11211): your data, sometimes without a password in old default setups.
- **Docker API** (2375): control of every container, which in practice means root on the host.

**Why it matters.** These services are the first ones that automated attacks look for. A single one reachable from the Internet is often enough for a break-in.

**Try it.** `faina-cli scan 192.168.1.0/24 --ports 445,3306,3389,5900,6379,2375`

**Defend.**

- Bind services to `localhost` or to the network that really needs them.
- Turn on authentication even at home.
- On the router, never forward these ports to the Internet; use a VPN to reach home.

> *Faina's note:* "A database open to everyone is not a database. It is a giveaway."
