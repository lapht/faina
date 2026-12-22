# Security policy

## Reporting a vulnerability

Please report vulnerabilities **privately** through GitHub:
go to the repository's **Security** tab and choose **Report a vulnerability**
(GitHub private vulnerability reporting). Do not open a public issue.

Useful details: affected version or commit, platform (PC or Switch with firmware and
Atmosphère version), steps to reproduce, and the impact you expect. Please do not include
data from networks you do not own.

You can expect an acknowledgement within 7 days. Fixes are released as soon as
practical, and reporters are credited unless they prefer otherwise.

## Scope

In scope: the engine (`core/`), `faina-cli`, the Switch app, the signature and
translation tooling, and the release workflow. Examples: memory-safety bugs in parsers,
ways for a hostile server to inject terminal escape sequences or crash Faina, ways to
make Faina scan targets outside the policy without the user's confirmation.

Out of scope: vulnerabilities in the networks or devices Faina reports on (that is what
the tool is for), and issues in Atmosphère, the Switch firmware or devkitPro.

## Supported versions

Faina is in development; only the latest `main` and the latest release are supported.
