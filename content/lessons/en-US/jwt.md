# JSON Web Tokens

**What it is.** A JWT (RFC 7519) is three Base64url parts joined by dots: `header.payload.signature`. Header and payload are plain JSON, **readable by anyone**: they are encoded, not encrypted.

**Decode is not verify.** `faina-cli tool jwt <token>` shows the content. It does **not** prove the token is genuine: anyone can write a token with `"admin": true`. Only checking the signature with the right key does that.

Things to look for:

- `"alg": "none"` or no signature: never accept it.
- `HS256` and friends use a **shared secret**: every service that can verify can also forge.
- `exp` (expiry) missing or very far away: a stolen token stays useful.
- Personal data in the payload: it travels in the clear inside the token.

**Defend.** Verify signatures with a library, pin the expected algorithm, keep expiry short, and never put secrets in the payload.

> *Faina's note:* "Base64 is not a lock. It is a slightly awkward font."
