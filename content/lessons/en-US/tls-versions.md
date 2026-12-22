# TLS versions

**What it is.** TLS encrypts HTTPS, mail and many other protocols. It has versions:

| Version | Status |
|---|---|
| SSL 3.0 | Broken (POODLE, 2014). Deprecated by RFC 7568. |
| TLS 1.0, 1.1 | Deprecated in 2021 by RFC 8996. |
| TLS 1.2 | Fine with modern cipher suites. |
| TLS 1.3 | Current (RFC 8446): faster, fewer weak options. |

**How Faina checks.** Modern TLS libraries refuse to speak the old versions at all, so Faina builds a minimal **ClientHello** by hand, offering one version at a time, and reads the server's answer: a ServerHello with that version means *accepted*; an alert or a closed connection means *rejected*. No data is exchanged beyond the first reply.

**Try it.** `faina-cli tls 192.168.1.10:443`

**Defend.** Allow TLS 1.2 and 1.3 only. In nginx: `ssl_protocols TLSv1.2 TLSv1.3;`. Old clients that cannot do TLS 1.2 need updating or isolation, not a weaker server.

> *Faina's note:* "If your server still speaks SSL 3.0, it also probably faxes."
