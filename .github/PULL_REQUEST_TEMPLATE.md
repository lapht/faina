## What and why

<!-- What does this change, and why? Link the issue if there is one. -->

## How it was tested

- [ ] `ctest --preset dev` passes
- [ ] New parsers or network-facing code have tests (and a fuzz target if they parse network data)
- [ ] Tested on a Switch (say firmware/Atmosphère version), or: only built/tested on PC

## Checklist

- [ ] No user-facing text in code; English strings added in `resources/i18n/en-US`
- [ ] No nmap data or other scanners' databases; signatures have a `source`
- [ ] No real network data (SSIDs, MACs, public IPs) and no secrets
- [ ] Within scope: own or authorized networks; no exploits, brute force, credential testing or DoS
- [ ] `CHANGELOG.md` updated if users will notice
