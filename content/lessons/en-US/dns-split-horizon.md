# Split-horizon DNS

**What it is.** A **resolver** turns names into addresses for your devices. Your network gives you one (usually the router, which asks your provider's). **Split-horizon** DNS means the same name gets different answers depending on who asks: inside your network `nas.home.arpa` is `192.168.1.20`; from outside it does not exist, or points elsewhere.

**What Faina compares.** It asks your network's resolver and, if you choose one, a second resolver the same names, and compares:

| Field | What it tells you |
|---|---|
| Response code | Found, no such name (NXDOMAIN), refused, server failure |
| Addresses | Where the name leads |
| TTL | How long the answer may be kept in a cache |

**Differences are usually fine.** Large services answer with different servers depending on where you ask from (load balancing, geography); resolvers that block ads answer nothing, or `0.0.0.0`, for what they block; caches count the TTL down from different moments.

**What deserves a look.**

1. **An internal name that a public resolver also answers.** Names like `router.lan` or `nas.home` can exist in public DNS. A device that asks a public resolver (another network, a VPN) then reaches someone else's server. Use `home.arpa` (RFC 8375): it is reserved for home networks and never exists publicly.
2. **A public name that points to a private address.** Normal in some setups, but it is also how DNS rebinding lets a web page reach devices on your network.
3. **A resolver that answers for names that do not exist.** Some providers return the address of a search page instead of NXDOMAIN.

**Try it.** `dig @192.168.1.1 nas.home.arpa` and `dig @9.9.9.9 nas.home.arpa` show the two horizons side by side.

**Privacy.** Plain DNS travels unencrypted, and a public resolver receives every name you ask it. Faina never asks one by default, and asks you every time.

> *Faina's note:* "Same question, two answers. Only one of them is from your house."
