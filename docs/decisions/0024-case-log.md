# 0024 Case log: format, matching and privacy

**Context.** 0.2 turns scans into investigations (#29) and later tools store their
results in them: the trust ledger (#30), UPnP mappings (#25), what devices reveal (#28),
DNS (#27) and the guest network test (#26). Next milestones (#44, #48) build on it too,
so the format has to last.

**Decision.**

- **One JSON file per case**, `cases/<id>.json` (schema
  `docs/schema/case-v1.schema.json`), written with `app::writeFileAtomic` and read
  with `readWithRecovery`, like settings and progress: a power loss leaves the old or
  the new file, never half of one. The id is 16 random hex digits and is also the
  file name, so nothing typed by the user ends up in a path.
- **Reports are embedded as exported** (`faina.report` v1), not converted. A case is
  then readable with the report schema alone, and old reports never need a second
  parser. Limits: 12 reports, 100 notes, 40 tool results, 8 MiB per file, 50 cases.
- **Finding status** (open, fixed, accepted, false positive) is stored only for the
  findings the user touched, keyed by finding id and target as written in the report.
  The list shown is the latest report's findings plus followed ones it no longer
  shows ("not in the latest report": the confirmation of a fix, or a device that was
  off).
- **Versioning.** `schema_version` changes only when a field is removed or changes
  meaning. Reading runs one migration step per version on the JSON document; the
  original file is copied to `<id>.json.v<N>.orig` before the first save in the new
  format. A file from a newer Faina, or a broken one, is never rewritten and never
  replaced by an older `.bak`: loading fails with `error.case_newer` or
  `error.case_invalid{field}`, and the list offers to delete it. A bare 0.1 report
  is the "version 0" case: the reports Faina 0.1 saved in `reports/` can be imported,
  and the originals stay where they are.
- **Comparison lives in the core** (`faina/compare.hpp`), without UI, so `faina-cli
  compare a.json b.json` and the app share it. Hosts are matched by address unless
  their announced identities (mDNS names, SSDP server and type) contradict it, then by
  a common mDNS name on another address, then, as a low-confidence guess, by an SSDP
  identity or a set of open services that is unique on both sides. There is no MAC
  address to match on: the Switch's `bsd:u` gives no ARP table. Address-only matches
  are "probably the same device", not certain. "Missing" means "did not answer this
  time"; when the later scan stopped early, closed ports are "not seen", and when the
  earlier one stopped early, new ports and hosts "may have been there already".
- **Personal values are maskable from the start** (`$defs/maskable`), for #28: unless
  the user chooses to keep them (`privacy.reveal_values`), a tool stores
  `{"masked": true, "length": n}` and nothing else, not even a prefix or a hash (names
  are guessable from a hash). Exports are the case as saved, so masked stays masked.
- **Exports** go to `exports/case-<id>.json` and `.html`. The HTML has no script and a
  `default-src 'none'` CSP, and every value is HTML-escaped after `sanitizeForDisplay`.
- **Privacy.** Cases are plain files on the SD card, not encrypted; the app says so on
  the cases screen and lets the user delete one case or all of them ("Delete all data"
  in Settings removes them too).

**Consequences.** The app's own report (`command: app-scan`) now records
`ports.probed`; for 0.1 app reports, which wrote 0, the presence of a port scan is
taken from the command. Encryption at rest is not offered: there is nowhere safe on a
console to keep a key, and a password prompt on every open would be theatre.
