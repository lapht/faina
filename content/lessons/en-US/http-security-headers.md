# HTTP security headers

Response headers that tell the browser to be more careful. They cost little and block whole classes of attacks.

| Header | What it does |
|---|---|
| `Strict-Transport-Security` | HTTPS only for this site, for a long time (HSTS). |
| `Content-Security-Policy` | Where scripts, styles and frames may come from. Limits cross-site scripting. |
| `X-Content-Type-Options: nosniff` | No guessing of file types. |
| `frame-ancestors` (CSP) or `X-Frame-Options` | Who may embed the page. Blocks clickjacking. |
| `Referrer-Policy` | How much of the address leaks to other sites. |

Cookies matter too: session cookies need `Secure` (HTTPS only), `HttpOnly` (no access from scripts) and `SameSite`.

**Try it.** `faina-cli http https://192.168.1.10` (add `--host name` if the site expects a name).

**Defend.** A reasonable starting point for a simple site:

```
Strict-Transport-Security: max-age=31536000; includeSubDomains
Content-Security-Policy: default-src 'self'; frame-ancestors 'self'
X-Content-Type-Options: nosniff
Referrer-Policy: strict-origin-when-cross-origin
```

Test the site after each change: a strict CSP can break pages that load scripts from elsewhere.

> *Faina's note:* "Headers are free. Incident response is not."
