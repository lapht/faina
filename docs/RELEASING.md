# Releasing

Releases are made from `main` with a `v*` tag; `.github/workflows/release.yml` builds,
tests and publishes them (`docs/decisions/0011-repository-workflow.md`). A tag that has
been published is never moved: fix problems with the next number (`-alpha.2`).

## Before the tag

1. CI on `main` is green.
2. macOS: start the **macOS** workflow by hand on the commit to release
   (`gh workflow run macos.yml --ref main`, then check it is the same commit). A failing
   step is fixed before the tag. If no runner arrives, retry at most twice, then go on
   and write "macOS not verified" in the release notes (decision 0020).
3. Mozilla CA list: `python3 tools/update_ca_bundle.py --check`. If a newer list is out,
   run `python3 tools/update_ca_bundle.py`, open a pull request and merge it first.
   `--verify` (CI) only proves the file matches its pinned SHA-256.
4. `python3 tools/check_i18n.py`: no errors; note the completion of each language.
5. `CHANGELOG.md`: move "Unreleased" under the new version and date.
6. For anything that runs on the console, a run of `docs/CONSOLE_TEST.md` on hardware,
   with the firmware and Atmosphère versions written in the release notes. Until then
   only pre-releases (`-alpha.N`, `-beta.N`) are published.

## After the tag

1. Wait for the Release workflow to finish.
2. Download the assets and check them:
   `sha256sum -c SHA256SUMS`, then `unzip -l faina-sd.zip` (must contain only
   `switch/faina/faina.nro`), then `python3 tools/nro_assets.py faina.nro --list`.
3. Mark the release as a pre-release unless it is a stable version.
