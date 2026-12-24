# 0028 Script language, layouts and the run gate (0.3)

**Context.** The USB Script Studio (#17-#24) types scripts on a computer through a USB
keyboard. Existing scripts use a Hak5 format whose name is a trademark; a keyboard sends
key positions, not characters; and a keyboard can do anything the person at the
computer can, so the dangerous part is the moment a run starts.

**Decision.**
- Faina has its own small language (`TYPE`, `TYPELN`, `PRESS`, `WAIT`, `KEY_WAIT`,
  `LINE_WAIT`, `REPEAT`, `#`), documented in `docs/SCRIPTS.md` and written from
  scratch. It also reads the common subset of other line-based scripts (`REM`, `STRING`,
  `STRINGLN`, `DELAY`, `DEFAULT_DELAY`, bare key lines) and calls it "compatible with a
  subset of DuckyScript", never by that name. Everything else is an error with its line:
  a script with an error never runs, not even in part.
- The parser produces layout-free events; `compile()` turns them into boot keyboard
  reports with a layout chosen by the user. Every press is followed by a release, so at
  most one character's keys are down at any time.
- Layouts are JSON data with W3C `KeyboardEvent.code` names for key positions, so a
  layout can be written without knowing HID usages. Dead keys are lists of strokes.
  `tools/check_layouts.py` (CI) and a unit test check every file.
- The player has no thread and no sleep: the caller drives it with a clock. Stop sends
  an all-zero report in every state, even when no key is down; errors, disconnection and
  exit go through the same path; pause releases keys first.
- Real keyboard outputs sit behind `RunGate`. It refuses every report except the
  all-zero release unless a run was opened with a `RunPermit` for exactly that script
  (name, hash, lines, duration, layout); a permit opens one run only. The interface
  creates a permit only when the user accepts the confirmation screen.
- Hard limits: 64 KiB, 2048 bytes per line, 2000 lines, 10000 actions after `REPEAT`,
  20000 typed characters, 60 s per `WAIT`, 10 minutes in total.

**Consequences.** Scripts that rely on variables, conditions, `HOLD`/`RELEASE` or USB
identity commands do not run in Faina. The time estimate of the parser is approximate
(one key per character); the program from `compile()` is exact. A wrong layout choice
types wrong characters: the simulator shows what each layout would receive.
