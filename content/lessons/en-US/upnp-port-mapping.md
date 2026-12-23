# UPnP port mapping

**What it is.** Your router uses **NAT**: devices at home share one public address, and the router only lets in what answers a connection they started. A **port forward** (port mapping) is an exception: "anything that arrives on external port 8080, send it to 192.168.1.20 port 80". With **UPnP IGD** any program on any device of your network can ask the router for such an exception, usually without a password and without asking you.

**What Faina reads.** It finds the router with SSDP, reads its description and asks for the list with `GetGenericPortMappingEntry`, one index at a time, until the router says the list ended. It never adds, changes or deletes a mapping.

| What you see | What it means |
|---|---|
| A list, even empty | The router lets any device read (and usually change) its mappings |
| Refused | The router does not let this device list mappings |
| Not supported | No UPnP port mapping service, or no way to list it |

**Forwarded is not the same as reachable.** A mapping says what the router *would* do with traffic on that port. Whether someone on the Internet can actually reach it also depends on other things:

- your provider may put you behind its own NAT (CGNAT), so nothing reaches your router at all;
- the device behind the mapping may be off, or no longer have that address;
- a firewall on the router or on the device may still block it.

Faina sees your router from the inside and cannot test from the Internet. To know for sure, test from outside (for example from a phone on mobile data) a port you own.

**Why it matters.** Games, consoles and video calls open mappings for good reasons. But malware and badly made devices (cameras, NAS) use the same door to make themselves reachable from the Internet, and mappings stay until they expire or the router restarts.

**Defend.**

1. Look at the list: for each entry, do you know the device and the program?
2. Remove what you do not recognise from the router's admin page (Faina does not change the router).
3. If nothing at home needs it, turn off UPnP port mapping on the router; forward the few ports you need by hand.
4. Never forward remote desktop, file sharing or databases: use a VPN to reach home.

> *Faina's note:* "A door your devices open by themselves. Check who is holding the keys."
