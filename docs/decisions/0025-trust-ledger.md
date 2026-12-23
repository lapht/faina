# 0025 Trust ledger and SSH host keys

**Context.** #30 asks Faina to remember the TLS identity of services the user follows
and to say what changed, without crying wolf, and to evaluate SSH host keys separately
without ever attempting a login.

**Decision (TLS).**

- An identity is the SHA-256 of the leaf certificate (DER) and of its
  SubjectPublicKeyInfo (as in RFC 7469), plus subject, issuer and validity. Both
  fingerprints are now in `CertInfo` and in the report (`sha256`, `spki_sha256`,
  optional fields of schema v1).
- Trust on first use: the first identity seen is accepted. A new one is compared with
  the closest accepted identity (same key, else same issuer, else the most recently
  seen) and classified, most ordinary first: *renewed* (same key), *new key* (same
  issuer), *new issuer*, *now self-signed*. Renewal is shown with the "OK" tone.
- No repeated alarms: every accepted identity is kept (up to 8 per service, the one
  seen longest ago is dropped), so the certificates behind a load balancer are
  accepted once each; an identity already reported and still waiting for the user is
  not reported again.
- The user accepts the new identity or marks it for checking. Texts describe the
  change and list likely causes, harmless first; none says an attack happened (a test
  checks titles, summaries and first causes in both languages).
- Storage uses the case archive (decision 0024): `cases/trust-ledger.json`, schema
  `faina.trust` v1, atomic writes with recovery, a newer or broken file is never
  rewritten. A check result can be saved into a case (`inspections`, tool `trust`).
  "Delete all data" removes it with the cases.
- Checks run one service at a time on a background job (one socket, which also suits
  the few BSD sessions of applet mode), can be stopped between services, and keep
  running if the user leaves the screen. Only local addresses can be followed.

**Decision (SSH): not in 0.2.** Reading an SSH host key needs the start of a real key
exchange: version banners, `KEXINIT`, then an ECDH/curve25519 exchange in which the
server signs the exchange hash with its host key (RFC 4253 section 8, RFC 8731). That
happens before authentication, so no login is involved, but:

- it means a second protocol implementation (packet framing, KEXINIT negotiation, at
  least curve25519-sha256 and an ssh-ed25519/ecdsa/rsa key blob parser), all hostile
  input, for a feature the version banner already hints at;
- some servers log or rate-limit incomplete key exchanges as failed connections, which
  on a shared network can look like a login attempt in their logs even though none
  is made;
- the fingerprint is only useful compared with what the user's SSH client already
  stores (`known_hosts`), which Faina cannot read on a console.

If it is added later it stops after `KEX_ECDH_REPLY` (host key received), sends
`DISCONNECT`, never sends `SERVICE_REQUEST` or any authentication message, and gets
its own fuzz target. Until then the ledger says SSH is not followed and why.
