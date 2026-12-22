# Redirect from HTTP to HTTPS

**What it is.** A site reachable over plain `http://` should answer with a **permanent redirect** (status 301 or 308) to its `https://` address, so that users and links end up on the encrypted version.

**Why it matters.** Over plain HTTP, anyone on the path can read and change pages, steal session cookies, or inject content. Without a redirect, every old bookmark or typed address keeps landing on the insecure version.

**Try it.** `faina-cli http 192.168.1.10` checks port 80 and reports where it redirects.

**Defend.**

- Serve the site over HTTPS (Let's Encrypt for public names; your own CA at home).
- Redirect all plain HTTP to HTTPS.
- Add **HSTS** on the HTTPS side so browsers stop trying HTTP at all (see the lesson `http-security-headers`).

> *Faina's note:* "A redirect is one line of configuration. Leaking a session is one coffee-shop Wi-Fi."
