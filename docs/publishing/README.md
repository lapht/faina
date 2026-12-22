# Publishing

Material for places where Faina could be listed. **Nothing here has been submitted.**
The maintainer decides if and when; the same goes for forums, social networks and
newsletters. Submit only a stable release that has passed `docs/CONSOLE_TEST.md`.

## Homebrew App Store (ForTheUsers)

`hbas/` holds a package for [fortheusers/switch-hbas-repo](https://github.com/fortheusers/switch-hbas-repo),
prepared on 2026-12-22 from what that repository documents and uses:

- Packages are added by pull request: a folder under `packages/` with a
  `pkgbuild.json` and local assets. The format is the one of
  [spinarak](https://github.com/fortheusers/spinarak); the repository's own
  `template.json` and existing packages (e.g. `Checkpoint`) are the reference, since the
  format has no full documentation yet.
- `category` is one of the values the app uses (`game`, `emu`, `tool`, `media`,
  `advanced`; `hb-appstore` `gui/Sidebar.hpp`): Faina is a `tool`.
- Images, as in existing packages: `icon.png` 256x150, banner `screen.png` 848x208,
  screenshots 1280x720. They are made by `hbas/make_assets.py` from `brand/` and from
  the PC screenshots of `tools/app_shots.py` (replace them with console screenshots once
  there are some).
- The metadata in that repository is published under CC BY-SA 4.0.

Before submitting:

1. Release `v0.1.0` exists and its `faina.nro` URL in `pkgbuild.json` works.
2. Update `version`, `changelog` and, if wanted, the screenshots.
3. Test the package as the repository's README says: run `spinarak` in a clone with
   only this package under `packages/`; it must build one package.
4. Open the pull request to `fortheusers/switch-hbas-repo` from the maintainer's account.
