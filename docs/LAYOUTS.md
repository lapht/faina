# Keyboard layouts for scripts

A layout file tells Faina which key, with which modifiers, types each character on a
computer set to that layout. Faina needs it because a USB keyboard only sends key
positions. Layouts are data, not code: adding one needs no programming, like a
translation ([TRANSLATING.md](TRANSLATING.md)).

## Layouts in Faina

| File | Layout | Computer setting |
|---|---|---|
| `data/layouts/en-US.json` | English (US) | Windows "US", macOS "U.S.", Linux "English (US)" |
| `data/layouts/it-IT.json` | Italian | Windows "Italian", Linux "Italian". macOS "Italian - Pro" should match; not verified on a Mac |

The Italian layout cannot type `` ` `` and `~`: there is no key for them on Windows.

## The file

```json
{
  "id": "it-IT",
  "name": { "en-US": "Italian", "it": "Italiano" },
  "hosts": { "en-US": "Windows \"Italian\", ...", "it": "Windows \"Italiano\", ..." },
  "chars": {
    "a": "KeyA",
    "A": "Shift+KeyA",
    "è": "BracketLeft",
    "@": "AltGr+Semicolon",
    "{": "Shift+AltGr+BracketLeft"
  },
  "missing": ["`", "~"]
}
```

- `id`: the file name without `.json`, for example `de-DE`.
- `name`: the layout name in English and Italian, as people know it.
- `hosts`: which setting on Windows, macOS and Linux it matches, in English and Italian.
  Say "not verified" for a system you could not try.
- `chars`: every character the layout can type. The value names the key by its
  **position on a US keyboard**, with modifiers in front, joined by `+`.
- `missing`: printable ASCII characters (space to `~`) that the layout has no key for.
  Every printable ASCII character must be in `chars` or in `missing`.

### Key names

Faina uses the names of the web's `KeyboardEvent.code`, which name the physical key as
it sits on a US keyboard, whatever it types:

| Name | Key (US keyboard) |
|---|---|
| `KeyA` ... `KeyZ` | letters |
| `Digit0` ... `Digit9` | the number row |
| `Backquote` | `` ` `` left of 1 |
| `Minus`, `Equal` | `-` and `=` right of 0 |
| `BracketLeft`, `BracketRight` | `[` and `]` |
| `Backslash` | `\` (on ISO keyboards: the key left of Enter, under it) |
| `Semicolon`, `Quote` | `;` and `'` |
| `Comma`, `Period`, `Slash` | `,` `.` `/` |
| `IntlBackslash` | the extra key between left Shift and Z on ISO keyboards |
| `IntlHash` | the ISO key left of Enter when a layout needs it apart from `Backslash` |
| `IntlRo`, `IntlYen` | Japanese keyboards |
| `Space`, `Tab`, `Enter` | themselves |

Modifiers: `Shift`, `AltGr` (right Alt; Option on a Mac), `Alt`, `Ctrl`.

### Dead keys

A character that needs two keys (a dead key, then a letter) is a list:

```json
"ã": ["Shift+Backquote", "KeyA"],
"~": ["Shift+Backquote", "Space"]
```

## Add a layout

1. Copy `data/layouts/en-US.json` to `data/layouts/<id>.json`.
2. Change `id`, `name` and `hosts`.
3. For each key of your keyboard, write what it types alone, with Shift, with AltGr and
   with Shift+AltGr. The on-screen keyboard of your system helps (Windows: "On-Screen
   Keyboard"; macOS: Keyboard Viewer; Linux: `gkbd-keyboard-display`).
4. List in `missing` the ASCII characters your layout cannot type.
5. Check: `python3 tools/check_layouts.py`. It finds duplicates (two characters on the
   same keys), unknown key names and missing ASCII characters.
6. Try a script with `faina-cli script simulate FILE --layout <id>`, then open a pull
   request. Say which systems you checked it on.

## Known limits

- Faina cannot know the computer's layout: the user chooses it.
- macOS may swap `Backquote` and `IntlBackslash` on ISO keyboards, depending on the
  keyboard type it detected (Keyboard Setup Assistant). Characters on those two keys
  can come out swapped on a Mac.
- Caps Lock on the computer turns letters into capitals; check it before a run.
