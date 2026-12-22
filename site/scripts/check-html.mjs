// SPDX-License-Identifier: GPL-3.0-or-later
// Validates the built HTML with html-validate (rules: .htmlvalidate.json). Turned off:
// require-sri (every resource is served from this site, SRI is for third-party ones),
// heading-level (Starlight puts the "On this page" h2 before the page's h1 in the
// markup; the visual and reading order is right).
import { execFileSync } from "node:child_process";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const site = join(dirname(fileURLToPath(import.meta.url)), "..");
execFileSync("npx", ["html-validate", "dist/**/*.html"], { cwd: site, stdio: "inherit" });
console.log("HTML valid");
