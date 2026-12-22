# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "tools"))
import update_ca_bundle as u  # noqa: E402

CERT = "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n"
PEM = ("## This file is subject to the terms of the Mozilla Public License 2.0.\n" + CERT * 60).encode()


def meta(pem=PEM, **kw):
    m = {"date": "2026-12-03", "sha256": hashlib.sha256(pem).hexdigest(), "certificates": 60}
    m.update(kw)
    return m


class CaBundleTest(unittest.TestCase):
    def test_repository_bundle_matches_its_metadata(self):
        with open(u.PEM, "rb") as f:
            self.assertEqual(u.verify(f.read(), u.load_meta()), [])

    def test_good(self):
        self.assertEqual(u.verify(PEM, meta()), [])

    def test_modified_file(self):
        self.assertTrue(any("sha256" in p for p in u.verify(PEM + b"x", meta())))

    def test_bad_date_and_count(self):
        problems = u.verify(PEM, meta(date="latest", certificates=3))
        self.assertEqual(len(problems), 2, problems)

    def test_license_notice_required(self):
        pem = CERT.encode() * 60
        self.assertTrue(any("MPL" in p for p in u.verify(pem, meta(pem))))

    def test_newest_date(self):
        html = '<a href="/ca/cacert-2026-11-05.pem">x</a> cacert-2026-12-03.pem cacert-2025-01-01.pem'
        self.assertEqual(u.newest_date(html), "2026-12-03")


if __name__ == "__main__":
    unittest.main()
