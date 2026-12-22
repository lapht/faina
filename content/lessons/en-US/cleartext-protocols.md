# Clear-text protocols: Telnet and FTP

**What it is.** Telnet (1969) and FTP (1971) were designed for networks where everyone trusted everyone. They send commands, data **and passwords** exactly as typed. Anyone who can see the traffic (on the same Wi-Fi, a compromised router, a shared switch) can read them.

**Why it matters.** Many cheap devices (old routers, cameras, IoT boards) still ship with Telnet enabled and default credentials. Automated malware scans the Internet for exactly this.

**How Faina sees it.** A Telnet server starts the conversation with option negotiation: the bytes `FF FD` (IAC DO) or `FF FB` (IAC WILL), defined in RFC 854. An FTP server greets with `220`.

**Defend.**

- Replace Telnet with **SSH**, and FTP with **SFTP** or FTPS.
- If a device can only do Telnet, isolate it on its own network segment and change the default password.
- Check the device's admin page: often there is a "Telnet" or "debug" switch.

> *Faina's note:* "Clear text is a postcard. Everyone at the post office reads postcards."
