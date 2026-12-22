# Encoding, hashing, encryption

Three different things that get confused all the time.

- **Encoding** (Base64, hex, URL encoding) changes the *representation* of data so it travels safely through text channels. It is fully reversible and needs **no key**. It protects nothing.
- **Hashing** (SHA-256, SHA-512) turns any input into a fixed-size fingerprint. It is **one-way**: you cannot get the input back, and a tiny change gives a completely different hash. Useful to check integrity. MD5 and SHA-1 are broken for security purposes (collisions can be produced).
- **Encryption** (AES, ChaCha20) hides data so that only who has the **key** can read it.

Passwords need a special case: not a plain hash, but a *slow* password hash (Argon2, scrypt, bcrypt) with a salt, so that guessing is expensive.

**Try it.**

```
faina-cli tool base64 encode "hello"
faina-cli tool hash sha256 "hello"
faina-cli tool url decode "a%20b%26c"
```

> *Faina's note:* "If you can undo it without a key, it was never a secret."
