# 0015 Engine severities and brand tones

**Context.** The engine has four severities (`info`, `low`, `medium`, `high`,
`core/include/faina/message.hpp`); the brand has four tones (`ok`, `info`, `warning`,
`risk`, `brand/tokens.json`), where `ok` means "checked and fine" and amber/`warning`
means "review".

**Decision.** `severityTone()` in `core/src/findings.cpp`:

| Engine | Tone | Word shown (EN / IT) |
|---|---|---|
| `high` | `risk` (coral) | High / Alto |
| `medium` | `warning` (amber) | Medium / Medio |
| `low` | `warning` (amber) | Low / Basso |
| `info` | `info` (muted) | Info / Info |
| (no finding, check passed) | `ok` (mint) | OK |

- A finding is never `ok`. `low` and `medium` share the colour but not the word or
  the order: lists sort by severity, then by host and port.
- The tone is never shown by colour alone: the app always pairs it with the icon of
  the same name from the icon atlas (`risk`, `warning`, `info`, `ok`) and the word.
- A unit test checks that every tone exists in `brand/tokens.json`.
