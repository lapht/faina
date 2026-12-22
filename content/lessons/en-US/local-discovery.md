# Discovering devices on the local network

**What it is.** Faina finds devices in four ways, all available to a normal application:

- **ICMP echo (ping):** "are you there?". Some devices do not answer by design.
- **TCP probes:** a connection attempt to a few common ports. Even a *refusal* proves the device exists.
- **mDNS (Bonjour, RFC 6762):** devices announce names and services such as printers (`_ipp._tcp`) or speakers. Faina asks once and listens.
- **SSDP (UPnP):** devices answer an `M-SEARCH` with their type and software.

**Why it matters.** You cannot protect what you do not know you have. A home network often holds more devices than its owner remembers: TVs, plugs, cameras, consoles.

**Try it.** `faina-cli discover` (your local network) or `faina-cli discover 192.168.1.0/24`.

**Defend.**

- Know your devices; give them names that do not reveal who you are.
- Disable **UPnP port mapping** on the router unless you need it: it lets devices open holes in your firewall without asking.
- Put IoT devices on a guest or separate network.

> *Faina's note:* "Your fridge is on the network. Your fridge has opinions about your firewall."
