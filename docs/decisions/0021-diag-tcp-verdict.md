# 0021 TCP diagnostics verdict, borealis language

Amends the TCP point of 0019.

**Context.** In 0.1.0-alpha.1 the TCP diagnostic failed only if the closed ports *and*
the silent address looked open. If `SO_ERROR` stays 0 after a refusal, ports 1 and 9
look open but `192.0.2.1` still times out (nothing answers there at all), and the test
said "inconclusive": it hid the very fault it exists to find.

**Decision.**
- If every control port (1 and 9) looks open, the result is **failed**, whatever the
  silent address does. If only some look open, the result is **inconclusive** with an
  explanation (a real service may listen there). **Passed** needs an open port, at least
  one refusal, no control port open and the silent address silent.
- For every port that looks open, a second, separate connection records the result of
  `getpeername()` (`ok`, `timeout` or an errno) as an independent hint. It does not
  change the verdict and the engine is unchanged: whether the engine should use it is
  decided with the data from the console (#12).
- The verdict is a separate function (`decideTcp`) so the case is tested without a
  network; a Linux-only test reproduces it end to end with a listener whose accept queue
  is full (the kernel drops the SYN, so the connection times out).

**borealis hints language.** borealis reads its own strings once, in the locale the
platform object picked at start (`Platform::APP_LOCALE_DEFAULT`); the platform has no
setter and `loadTranslations()` would load the same locale again. Changing it at run
time would need a change to borealis, so the app keeps asking for a restart after a
language change. Faina's own strings already change at once.
