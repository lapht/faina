# What your devices reveal

**What it is.** To be found without configuration, devices announce themselves on the local network. With **mDNS and DNS-SD** (Bonjour, RFC 6762 and RFC 6763) a device lists its services, then for each one an *instance name*, a host and port (SRV record) and a few `key=value` details (TXT record). With **SSDP** (UPnP) it points to an XML *description* with its name, model and serial number.

**Who can see it.** Anyone on the **same local network**: your other devices, guests on your Wi-Fi, a shared network at a hotel or in a dorm. These announcements are multicast on the local link: they do not go to the Internet, and the router does not forward them. On a public Wi-Fi they are as visible as your device's name.

**What Faina sorts.**

| Category | Examples | Why it matters |
|---|---|---|
| Personal names | "Anna's iPhone", a printer note "Anna's study" | Tells others who owns the device and who lives there |
| Unique identifiers | serial numbers, UUIDs, hardware addresses | Lets a device be recognised again, even on another network |
| Model and firmware | model names, software versions | Helps someone look for known problems |
| Internal paths | admin page URLs, paths | Shows where to knock |
| Services | `_ipp._tcp`, `_airplay._tcp` | Says what the device can do |

**How sure Faina is.** Each rule comes from a document (the RFCs, the Bonjour Printing Specification, UPnP Device Architecture, vendors' public notes) and says how often it may be wrong. A name like "Kids Room TV" is not a person's name; "Anna's" probably is. When Faina is not sure, it says so.

**Defend.**

1. Rename devices with neutral names ("Living room TV", not "Anna's TV"): most phones, computers and TVs let you do it in their settings.
2. Turn off sharing features you do not use (AirPlay receiver, printer sharing, media server): fewer services, fewer announcements.
3. On shared networks, use a guest network or client isolation so strangers do not see your devices.
4. Faina saves these values masked in cases and exports unless you choose otherwise.

> *Faina's note:* "Your fridge introduces itself by full name. I just listen."
