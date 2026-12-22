# 0011 Repository workflow

- `main` is protected: the required CI checks must pass (macOS is not part of CI, see 0020), no force pushes, no deletions, no required
  approvals (single maintainer). Changes go through small pull requests.
- GitHub Actions: minimal `permissions`, third-party actions pinned by commit SHA,
  `pull_request` (not `pull_request_target`) so forks never see secrets.
- The devkitPro image is pinned to a dated tag (`20260219`, the newest on 2026-12-22).
- Releases: pushing a `v*` tag builds, tests and publishes the `.nro`, an SD-card zip
  (`switch/faina/faina.nro`) and SHA-256 checksums; tags with a suffix (`-alpha.1`)
  become pre-releases.
