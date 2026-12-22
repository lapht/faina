# 0016 Mozilla CA list

**Context.** Without a list of certificate authorities every chain was "not checked"
on the console.

**Decision.**
- `data/ca/cacert.pem` is curl's PEM extract of Mozilla's root store
  (https://curl.se/docs/caextract.html), MPL 2.0, unmodified. It is pinned by the dated
  file name and SHA-256 in `data/ca/cacert.json`; CMake refuses to configure if the file
  does not match, CI runs `tools/update_ca_bundle.py --verify`.
- The `.nro` romfs carries it as `ca/cacert.pem` (plus `cacert.json`); the app passes it
  to the chain check and shows its date under About (`faina::caBundleDate()`).
  `faina-cli` keeps using the system bundle unless `--ca-file` is given.
- Updating is a maintainer step before each release (`docs/RELEASING.md`):
  `tools/update_ca_bundle.py --check`, then without arguments to download the newest
  dated list and verify it against the SHA-256 that curl publishes next to it.
- Self-signed certificates: on a local address (loopback, RFC 1918, link-local) the
  engine reports `tls_cert_self_signed_local` (low) and does not add
  `tls_chain_untrusted` when "not trusted" is the only chain problem; on any other
  address `tls_cert_self_signed` (medium) and the broken chain are both reported. The
  explanations say why the same certificate is normal at home and a problem in public.
- Tests: a test CA makes a valid chain "trusted" (e2e); the Mozilla list is fully
  parsed by the linked mbedTLS and does not trust the test CA.

**Limits.** No revocation checks (CRL/OCSP need the Internet). The list ages: an
outdated list can call a new CA untrusted, which is why it is refreshed per release.
