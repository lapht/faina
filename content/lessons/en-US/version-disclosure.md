# Version disclosure

**What it is.** Many services announce their exact software and version: `SSH-2.0-OpenSSH_8.2p1`, `Server: nginx/1.18.0`, `X-Powered-By: PHP/7.4.3`.

**Why it matters.** Vulnerabilities are published per version. An exact version lets an attacker skip the guessing and try the right exploit first. Hiding the version does **not** fix anything: an old version stays vulnerable. But it removes a free hint.

**Try it.** `faina-cli http 192.168.1.10` and look at `Server` and `X-Powered-By`.

**Defend.**

1. **Update first.** This is the real fix.
2. Reduce detail where the software allows it: `server_tokens off;` (nginx), `ServerTokens Prod` (Apache), `expose_php = Off` (PHP).
3. Some banners (like SSH's) are required by the protocol: keep them, keep the software current.

> *Faina's note:* "Hiding the version of old software is like hiding the date on expired yogurt."
