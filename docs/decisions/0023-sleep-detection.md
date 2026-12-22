# 0023 Noticing sleep during a scan

**Context.** In v0.1.0 a scan carried on after the console slept (#75). The app only
listened for `AppletHookType_OnResume`, which libnx calls on `AppletMessage_Resume`;
the libnx header says that message is sent only after
`appletSetRestartMessageEnabled(true)`, and neither Faina, borealis nor libnx calls it.
After sleep the connections that were in flight are not reliable (timeouts look like
"no answer"), so the scan must stop as *Interrupted*.

**Decision.** Two independent signals, whichever comes first:

- At start-up the app calls `appletSetRestartMessageEnabled(true)` (ISelfController 14),
  so the resume hook can fire. Whether it does after sleep is checked on a console.
- While a scan runs, a small watch thread (64 KiB stack) looks at the clocks every
  250 ms (`SleepDetector`). It stops the scan if the wall clock moved more than 10 s
  further than the monotonic clock (the monotonic clock stopped during sleep), or the
  monotonic clock moved more than 10 s between two looks (it kept going while no thread
  ran). It is not known yet which of the two happens on a Switch, so both are checked.
  The checks are in a separate thread because the scan thread can be inside a single
  TLS or HTTP check for tens of seconds.

The saved notes say which signal stopped the scan (`note.sleep_resume`,
`note.sleep_clock`), and the scan screen shows it, so a console test tells which one
works.

**Accepted risks.** borealis sets `AppletFocusHandlingMode_NoSuspend`, so the HOME
menu should not pause the app and a scan should go on behind it; this is not checked on
a console. If HOME does pause it for more than 10 s, the scan stops as *Interrupted*,
which is right: its connections were frozen too. A wall
clock corrected forward by more than 10 s during a scan (a network time sync on a
console with a wrong clock) also stops it as *Interrupted*; the scan can be started
again. A PC that suspends behaves like a console that sleeps.
