# 0003 Translation format

**Decision.** Compatible with borealis (`xfangfang/borealis`, `library/lib/core/i18n.cpp`):
- `resources/i18n/<locale>/<file>.json`, nested objects of strings. A file's stem is the
  first key segment: `finding.json` + `telnet_open.title` = id `finding.telnet_open.title`
  (borealis: `"finding/telnet_open/title"_i18n`).
- Locale directory names are borealis codes: `en-US` (reference, `LOCALE_DEFAULT`), `it`, ...
- Placeholders are named, fmt-style: `{port}`. borealis formats with
  `fmt::format(fmt::runtime(str), args...)`, so the app will pass `fmt::arg("port", ...)`.
  Literal braces are `{{` and `}}`.
- Missing keys fall back to `en-US`, then to the id itself (same as borealis).
- The core never returns sentences: findings, errors and notes are ids plus named params.
- Lessons: `content/lessons/<locale>/<id>.md`, same id in every language.

**Checks.** `tools/check_i18n.py` (CI): errors for invalid JSON, unknown files/keys,
placeholder sets that differ from English, unknown locale codes; warnings with a
completion percentage for missing keys/lessons. C++ tests check that every id used in
code and every finding in the catalog has English text.

Developer diagnostics (signature validation errors, used by contributors and CI) are
English only.
