#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Mozilla CA bundle (curl's PEM extract) for certificate chain checks.

  update_ca_bundle.py --verify   offline: data/ca/cacert.pem matches data/ca/cacert.json
  update_ca_bundle.py --check    online: is a newer dated bundle published? (exit 1 if so)
  update_ca_bundle.py            online: download the newest dated bundle, verify it
                                 against curl's published SHA-256, rewrite both files

Source: https://curl.se/docs/caextract.html (MPL 2.0). The dated file name
(cacert-YYYY-MM-DD.pem) pins the version; its SHA-256 is recorded in cacert.json.
Only the maintainer runs the online modes; the build never downloads anything.
"""
import argparse
import hashlib
import json
import os
import re
import sys
import urllib.request

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
PEM = os.path.join(ROOT, "data", "ca", "cacert.pem")
META = os.path.join(ROOT, "data", "ca", "cacert.json")
INDEX = "https://curl.se/docs/caextract.html"
BASE = "https://curl.se/ca/"
DATED = re.compile(r"cacert-(\d{4}-\d{2}-\d{2})\.pem")


def fetch(url):
    req = urllib.request.Request(url, headers={"User-Agent": "faina-update-ca-bundle"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return r.read()


def newest_date(index_html):
    dates = sorted(set(DATED.findall(index_html)))
    if not dates:
        raise SystemExit("no dated bundle found on " + INDEX)
    return dates[-1]


def verify(pem_bytes, meta):
    """Returns a list of problems (empty if the bundle matches its metadata)."""
    problems = []
    digest = hashlib.sha256(pem_bytes).hexdigest()
    if digest != meta.get("sha256"):
        problems.append(f"sha256 {digest} differs from cacert.json {meta.get('sha256')}")
    if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", meta.get("date", "")):
        problems.append("cacert.json has no valid date")
    text = pem_bytes.decode("ascii", "replace")
    if "Mozilla Public License 2.0" not in text:
        problems.append("the MPL 2.0 notice is missing from cacert.pem")
    count = text.count("-----BEGIN CERTIFICATE-----")
    if count < 50:
        problems.append(f"only {count} certificates")
    if meta.get("certificates") != count:
        problems.append(f"cacert.json says {meta.get('certificates')} certificates, file has {count}")
    return problems


def load_meta():
    with open(META, encoding="utf-8") as f:
        return json.load(f)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    g = ap.add_mutually_exclusive_group()
    g.add_argument("--verify", action="store_true")
    g.add_argument("--check", action="store_true")
    args = ap.parse_args(argv)

    if args.verify:
        with open(PEM, "rb") as f:
            problems = verify(f.read(), load_meta())
        for p in problems:
            print(f"::error file=data/ca/cacert.pem::{p}")
        if not problems:
            meta = load_meta()
            print(f"CA bundle OK: {meta['date']}, {meta['certificates']} certificates")
        return 1 if problems else 0

    date = newest_date(fetch(INDEX).decode("utf-8", "replace"))
    current = load_meta().get("date") if os.path.exists(META) else None
    if args.check:
        if current == date:
            print(f"CA bundle is current: {date}")
            return 0
        print(f"newer CA bundle available: {date} (repository has {current}); run tools/update_ca_bundle.py")
        return 1

    name = f"cacert-{date}.pem"
    pem = fetch(BASE + name)
    published = fetch(BASE + name + ".sha256").decode("ascii").split()[0]
    digest = hashlib.sha256(pem).hexdigest()
    if digest != published:
        raise SystemExit(f"SHA-256 mismatch for {name}: got {digest}, curl.se says {published}")
    meta = {
        "date": date,
        "source": BASE + name,
        "sha256": digest,
        "certificates": pem.decode("ascii", "replace").count("-----BEGIN CERTIFICATE-----"),
        "license": "MPL-2.0",
    }
    problems = verify(pem, meta)
    if problems:
        raise SystemExit("; ".join(problems))
    with open(PEM, "wb") as f:
        f.write(pem)
    with open(META, "w", encoding="utf-8") as f:
        json.dump(meta, f, indent=2)
        f.write("\n")
    print(f"updated CA bundle: {date} ({meta['certificates']} certificates), was {current}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
