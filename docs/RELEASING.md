# Releasing

Releases are made from `main` with a `v*` tag; `.github/workflows/release.yml` builds,
tests and publishes them (`docs/decisions/0011-repository-workflow.md`). A tag that has
been published is never moved: fix problems with the next number (`-alpha.2`).

## Before the tag

1. CI on `main` is green, and the non-required macOS job has been looked at.
2. Mozilla CA list: `python3 tools/update_ca_bundle.py --check`. If a newer list is out,
   run `python3 tools/update_ca_bundle.py`, open a pull request and merge it first.
   `--verify` (CI) only proves the file matches its pinned SHA-256.
3. `python3 tools/check_i18n.py`: no errors; note the completion of each language.
4. `CHANGELOG.md`: move "Unreleased" under the new version and date.
5. For anything that runs on the console, a run of `docs/CONSOLE_TEST.md` on hardware,
   with the firmware and Atmosphère versions written in the release notes. Until then
   only pre-releases (`-alpha.N`, `-beta.N`) are published.

## After the tag

1. Wait for the Release workflow to finish.
2. Download the assets and check them:
   `sha256sum -c SHA256SUMS`, then `unzip -l faina-sd.zip` (must contain only
   `switch/faina/faina.nro`), then `python3 tools/nro_assets.py faina.nro --list`.
3. Mark the release as a pre-release unless it is a stable version.
