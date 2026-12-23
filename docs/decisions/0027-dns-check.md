# 0027 DNS comparison: which resolvers, which names, what counts

**Context.** #27 compares the resolver the network gives with a second one. Asking a
public resolver sends the user's names to a third party, unencrypted.

**Decision.**

- **The network's resolver** comes from the system: on Switch `nifmGetCurrentIpConfigInfo`
  (primary and secondary DNS, `struct in_addr` values, already returned with the address
  and gateway); on PC `/etc/resolv.conf`, or `/run/systemd/resolve/resolv.conf` when the
  first only lists the systemd-resolved stub (127.0.0.53). The user can set it by hand.
  When none is known the app says so and stops: it never falls back to a public resolver.
- **The second resolver** is empty by default. If it is outside the local network, the
  app shows the resolver and the exact names before each run and asks; there is no
  "remember my choice".
- **Plain DNS over UDP**, one question at a time, one socket, a random 16-bit id, and
  only an answer from the resolver's own address and port, with that id and the same
  question, is accepted (one retry after half the timeout). The answer goes through
  `parseDnsMessage`, the parser mDNS uses (now with question types, sections, response
  code and CNAME targets), fuzzed by `fuzz_dns`.
- **Internal names** are single labels and names under `home.arpa` (RFC 8375) or common
  home suffixes (`lan`, `local`, `internal`, `intranet`, `corp`, `home`, `localdomain`,
  `private`). Everything else is public.
- **Nonexistent names**: one random label under `example.com` (RFC 2606, no wildcard),
  not under `.invalid`, which resolvers may answer locally without showing the rewriting
  this test is looking for.
- **Severity**: a difference alone is `dns_answers_differ`, information, with the likely
  legitimate reasons (blocking, load balancing, split horizon, cache TTL). Low: an
  internal name answered by a public resolver, a public name answered with a private
  address (split horizon or DNS rebinding), a resolver that answers for names that do
  not exist.

**Not done.** DNS over TLS/HTTPS, AAAA (Faina is IPv4-only, decision 0004), DNSSEC.
