# 0020 macOS CI started by hand

Supersedes 0012.

**Context.** The macOS job sometimes waits in the queue without getting a runner and
GitHub cancels it after about 15 minutes. `continue-on-error` does not cover a
cancelled job, so the whole CI run showed as failed although every other job was green.
In addition, a new push to `main` cancelled the CI of the previous commit.

**Decision.**
- macOS lives in `.github/workflows/macos.yml`, started only by hand
  (`workflow_dispatch`): no push, pull request or schedule trigger. Same steps, minimal
  permissions, actions pinned by SHA, no `continue-on-error`: when it runs, its result is
  real.
- `ci.yml` cancels superseded runs only for pull requests
  (`cancel-in-progress: ${{ github.event_name == 'pull_request' }}`).
- "macOS (clang)" is not a required check on `main`. Required checks: Linux (gcc),
  ASan + UBSan, Fuzz (smoke), Translations and signatures, Switch .nro, App (PC).
- Before every release tag, `macos.yml` is started on the commit to release. A failing
  step is fixed before tagging. If no runner arrives, it is retried at most twice; then
  the release goes ahead and its notes say that macOS was not verified.

**Consequences.** macOS regressions are found at release time, not on every PR. The
macOS-specific code is small (`platform_posix.cpp`).
