# Certificates

**What it is.** A TLS certificate binds a public key to names (like `printer.home.arpa`). A certificate authority (CA) signs it; your device trusts a list of CAs.

Faina checks:

- **Expiry:** after `not after`, clients refuse the connection.
- **Name:** the *Subject Alternative Names* must include the name or address you used.
- **Chain:** the certificates must lead to a trusted CA. Faina uses Mozilla's list (the one Firefox uses, as published by the curl project); the app shows its date under *About*.
- **Self-signed, at home or in public.** A self-signed certificate vouches for itself. On a router, printer or NAS at a private address this is normal: no public CA can issue a certificate for `192.168.x.x`. The connection is still encrypted; what is missing is proof of identity the first time. On a public site the same thing is a real problem, because every visitor sees a warning and cannot tell the site from an impostor. Faina reports the two cases differently.
- **Strength:** no MD5/SHA-1 signatures, RSA keys of at least 2048 bit.

**The clock problem.** Expiry depends on today's date. A console with a wrong clock would call every certificate expired (or valid). If the date is not plausible, Faina says so and does **not** judge expiry.

**Try it.** `faina-cli tls 192.168.1.10:443 --sni name` (use `--ca-file bundle.pem` to choose which CAs to trust).

**Defend.** Automate renewal (ACME/Let's Encrypt for public names). At home, create a small private CA and install its root certificate on your devices instead of clicking through warnings.

> *Faina's note:* "Clicking 'continue anyway' is a habit. Attackers love habits."
