# Scripts for the USB Script Studio

Faina 0.3 can play a short script as a USB keyboard: it types text and presses key
combinations on a computer connected with a cable. This page describes the script
language. Nothing in it is specific to the Switch: the same scripts are checked and
simulated on PC with `faina-cli script check` and `faina-cli script simulate`.

Use scripts only on computers you own or may test. A keyboard can do anything the
person at the computer can do: Faina simulates every script first, asks before every
run and stops at once when you press the stop button, but it cannot make an arbitrary
script harmless.

## The format

- A plain text file in UTF-8, one command per line. `.txt` and `.ducky` files are
  read the same way.
- The command is the first word, in capitals or not. Its argument is the rest of the
  line after one space.
- Lines may start with spaces. Empty lines do nothing.
- Every problem is reported with its line number. A script with an error does not run
  at all, not even its first lines.

## Commands

| Command | What it does | Example |
|---|---|---|
| `# text` | A comment, ignored. `//` works too | `# open the editor first` |
| `TYPE text` | Types the text exactly as written, spaces included | `TYPE Hello, world` |
| `TYPELN text` | Types the text, then presses Enter | `TYPELN echo ok` |
| `PRESS keys` | Presses keys together, then releases them. Modifiers and keys are joined with `+` or spaces | `PRESS CTRL+S`, `PRESS ENTER` |
| `WAIT ms` | Waits this many milliseconds (at most 60000) | `WAIT 500` |
| `KEY_WAIT ms` | Pause after each key press and each release, from here on (5 to 1000, default 20) | `KEY_WAIT 40` |
| `LINE_WAIT ms` | Pause after each command, from here on (0 to 10000, default 0) | `LINE_WAIT 100` |
| `REPEAT n` | Runs the previous command `n` more times (1 to 1000) | `REPEAT 3` |

`TYPE` types characters; which keys that takes depends on the keyboard layout of the
computer (see [Layouts](#layouts)). A tab inside the text types the Tab key. Other
invisible characters (control characters, text direction marks) are an error.

`PRESS` names keys by position:

- Modifiers: `CTRL` (`CONTROL`), `SHIFT`, `ALT` (`OPTION`), `GUI` (`WINDOWS`, `COMMAND`,
  `CMD`, `META`, `SUPER`), `ALTGR` (`RIGHT_ALT`).
- Named keys: `ENTER` (`RETURN`), `ESC` (`ESCAPE`), `BACKSPACE`, `TAB`, `SPACE`,
  `CAPSLOCK`, `F1` to `F12`, `PRINTSCREEN`, `SCROLLLOCK`, `PAUSE` (`BREAK`), `INSERT`,
  `HOME`, `PAGEUP`, `DELETE` (`DEL`), `END`, `PAGEDOWN`, `RIGHT`, `LEFT`, `DOWN`, `UP`
  (also `UPARROW` and so on), `NUMLOCK`, `MENU` (`APP`).
- Any single character: the key that types it on the chosen layout. `PRESS CTRL+s` and
  `PRESS CTRL+S` are the same: a letter means its key, not Shift.
- At most 6 keys at once, plus modifiers.

## Reading other scripts

Faina also reads the common subset of other line-based keyboard scripts ("compatible
with a subset of DuckyScript"; DuckyScript is a trademark of Hak5, and Faina's language
is its own). These lines are understood:

| Line | Same as |
|---|---|
| `REM text` | `# text` |
| `STRING text`, `STRINGLN text` | `TYPE text`, `TYPELN text` |
| `DELAY ms` | `WAIT ms` |
| `DEFAULT_DELAY ms`, `DEFAULTDELAY ms` | `LINE_WAIT ms` |
| `ENTER`, `GUI r`, `CTRL ALT DELETE` (a line that starts with a key or modifier name) | `PRESS ...` |

Anything else from those formats (variables, `IF`, `WHILE`, functions, `HOLD` and
`RELEASE`, `ATTACKMODE`, `EXFIL`, random characters, button and LED commands, USB
identities) is reported as **not supported**, with its line. Nothing is skipped
silently.

## Limits and checks

Scripts are untrusted files: these limits are hard errors.

| Limit | Value |
|---|---|
| File size | 64 KiB |
| Line length | 2048 bytes |
| Lines | 2000 |
| Actions after `REPEAT` | 10000 |
| Characters typed in total | 20000 |
| One `WAIT` | 60 s |
| Estimated run time | 10 minutes |

Warnings do not stop a script, but you see them before every run: `WAIT 0` and a pause
at the end (no effect), a pause longer than 10 s, more than 50 repetitions, more than
300 lines, a run longer than 2 minutes, a script that only waits, an empty `TYPE`.

The estimated time counts one key per character with `KEY_WAIT` after the press and
after the release. The simulator gives the exact time for the chosen layout.

## Layouts

A USB keyboard sends key positions, not letters. The key that types `y` on a US
computer types `z` on a German one, and `@` on a US keyboard is `"` on an Italian one.
So every preview and run needs the layout the **computer** uses; Faina cannot detect
it. A character that the chosen layout cannot type is an error before anything is
sent, with its line and column. The layouts and how to add one: [LAYOUTS.md](LAYOUTS.md).

## Try it on PC

```sh
faina-cli script check my-script.txt
faina-cli script simulate my-script.txt --layout it-IT
faina-cli script layouts
```

`check` prints the summary and every error and warning (exit code 1 if there are
errors). `simulate` also prints each key with its line and time, and the text a
computer with that layout would receive. Neither sends anything anywhere.

## Example

```text
# Types a greeting in an open text editor. Nothing else.
KEY_WAIT 30
TYPE Hello from Faina!
PRESS ENTER
WAIT 500
TYPELN This was typed by a keyboard you did not touch.
```
