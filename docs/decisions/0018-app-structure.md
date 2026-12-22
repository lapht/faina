# 0018 App structure

- `app/logic/` (`faina_applogic`): everything that is not drawing, with no borealis
  dependency, unit-tested on PC (`tests/unit/test_app_logic.cpp`): storage, settings,
  progress, scan session, diagnostics, lessons, quizzes, challenges.
- `app/source/`: borealis screens (`ui/`), platform services (`services_switch.cpp`,
  `services_pc.cpp`), the Switch `Platform`.
- **Threads.** The engine is synchronous and `getaddrinfo` and the TLS client block, so
  scans and diagnostics run on worker threads (`Worker`, 512 KiB stack for mbedTLS). The
  UI polls a snapshot under a mutex every 200 ms; results come back to the UI thread
  with `brls::sync`. Stopping is cooperative (`CancelToken`, checked at least every
  50 ms by the engine).
- **Interruptions.** The scan checks the network about once a second (nifm on Switch)
  and stops with "network lost"; on resume from sleep (`AppletHookType_OnResume`) a
  running scan stops as "interrupted", because sockets do not survive sleep; closing the
  app stops and joins the worker. Before a scan the app checks free memory
  (`svcGetInfo`) and shows a message instead of starting when it is short.
- **Data.** Everything lives in `sdmc:/switch/faina/` (settings, progress, `reports/`,
  `diagnostics/`). Writes go to `<file>.tmp`, are flushed with `fsync`, the old file is
  renamed to `.bak`, then the new one takes its place; readers fall back to `.bak` and
  `.tmp`, and the user is told when a damaged file was replaced. The Switch file system
  refuses to rename onto an existing name, hence the `.bak` step.
- **PC.** Data in `$FAINA_DATA_DIR` or `~/.local/share/faina`. `FAINA_SCAN_TARGET`,
  `FAINA_GATEWAY` and `FAINA_SCAN_PORTS` point the scan at loopback test servers;
  `FAINA_SHOTS` runs the screenshot tour (PC builds only).
- **Severity.** Tones follow decision 0015; every chip has icon, word and colour.
- **Language.** The console language by default (`setGetSystemLanguage`), or the one
  chosen in Settings; English is the fallback for any missing text.
