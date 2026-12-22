# Service identification

**What it is.** An open port says that *something* listens, not *what*. Port 22 is usually SSH, but nothing stops a web server from using it. To find out, Faina talks to the service in the most harmless ways it knows:

1. **Banner:** it connects and waits. Many protocols (SSH, FTP, SMTP, POP3, IMAP, VNC) introduce themselves first.
2. **HTTP:** if nothing arrives, it sends a plain `GET /` and reads the reply headers.
3. **TLS:** it sends a ClientHello and checks whether a TLS server answers.

The answer is compared with *signatures* written for Faina from RFCs and documentation (`data/signatures/`). Each result shows the **evidence** (the line that matched) and a **confidence**:

- *high:* a precise signature matched, like `SSH-2.0-OpenSSH_9.6`;
- *medium:* the protocol is clear but the product is not;
- *low:* only the port number suggests the service.

**Why it matters.** Knowing what runs, and which version, tells you what to update. It tells an attacker the same thing, which is why banners deserve attention too.

**Try it.** `faina-cli scan 192.168.1.10 --ports 22,80,443`

**Defend.** Keep an inventory of what runs on your devices. Unknown services are the first thing to investigate.

> *Faina's note:* "A port number is a guess. A banner is a confession."
