# Service signatures

Signatures live in `data/signatures/*.json` and are written for Faina. **Do not copy
from nmap or other scanners** (license: see `docs/decisions/0005-signature-format.md`).
Base each one on an RFC, the vendor's documentation, or a server you ran yourself, and
say which in `source`.

## File format

```json
{
  "schema_version": 1,
  "ports": [ {"port": 22, "service": "ssh"}, {"port": 443, "service": "https", "tls": true} ],
  "signatures": [
    {
      "id": "ssh.openssh",
      "service": "ssh",
      "product": "OpenSSH",
      "probe": "banner",
      "confidence": "high",
      "match": {"line": "SSH-2.0-OpenSSH_{version}"},
      "source": "RFC 4253 section 4.2"
    }
  ]
}
```

- `id`: unique, `<service>.<variant>`.
- `service`: lowercase letters, digits, `-`. Technical name, not translated.
- `probe`: what produced the data:
  - `banner`: Faina connected and waited (server speaks first);
  - `http`: the reply to `GET / HTTP/1.1` with `Host` and `Connection: close`;
  - `tls`: the raw reply to a ClientHello.
- `confidence`: `high` (precise), `medium` (protocol clear, product not), `low`.
  Higher confidence signatures are tried first; within the same level, file order.
- `ports` (optional): low-confidence fallback when nothing matches; `tls: true` makes
  identification try TLS before HTTP on that port.

## Match conditions

All conditions in `match` must hold.

| Key | Meaning |
|---|---|
| `line` | a pattern tried against each line (first 64 lines, 512 bytes each) |
| `contains` | literal text anywhere in the reply |
| `prefix_hex` | the reply starts with these bytes, e.g. `"fffd"` |
| `hex_at` | `{"offset": 3, "hex": "000a"}`: bytes at a fixed offset |
| `icase` | `true`: literals are case-insensitive |
| `version_at` | take the version from a run of version characters at this offset |

### Line patterns

- Literal text, anchored at the **start** of the line (the end is open).
- `{version}` captures letters, digits and `. _ + ~ : -`; any other `{name}` captures
  non-space characters. A capture stops at the first occurrence of the text that
  follows it in the pattern.
- `*` skips to the first occurrence of the following text.
- `\` escapes the next character (`\\*` in JSON for a literal `*`).
- A pattern starts with literal text, has at most 6 captures/wildcards and never two in
  a row. Matching is linear: no backtracking.

## Check

```sh
build/dev/cli/faina-cli signatures check
```

Add a test line in `tests/unit/test_signatures.cpp` (`RepoSignatures`) with a banner
from your test server (use documentation addresses, not real ones).
