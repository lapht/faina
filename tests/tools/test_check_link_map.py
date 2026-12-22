# SPDX-License-Identifier: GPL-3.0-or-later
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "tools"))
import check_link_map  # noqa: E402

GOOD = """Archive member included to satisfy reference by file (symbol)

core/libfaina_core.a(toolbox.o)
                              app/main.o (faina::toolbox::hash)
_deps/mbedtls-build/library/libmbedcrypto.a(md.o)
                              core/libfaina_core.a(toolbox.o) (mbedtls_md_info_from_type)

Discarded input sections

LOAD app/main.o
LOAD core/libfaina_core.a
LOAD _deps/mbedtls-build/library/libmbedcrypto.a
LOAD /opt/devkitpro/libnx/lib/libnx.a
"""


class LinkMapTest(unittest.TestCase):
    def test_pinned_build_only(self):
        errors, archives = check_link_map.check(GOOD)
        self.assertEqual(errors, [])
        self.assertIn("_deps/mbedtls-build/library/libmbedcrypto.a", archives)

    def test_portlibs_member_fails(self):
        bad = GOOD.replace(
            "\nDiscarded",
            "/opt/devkitpro/portlibs/switch/lib/libmbedtls.a(ssl_tls.o)\n"
            "                              /opt/devkitpro/portlibs/switch/lib/libcurl.a(x.o) (mbedtls_ssl_init)\n"
            "\nDiscarded",
        )
        errors, _ = check_link_map.check(bad)
        self.assertEqual(len(errors), 1)
        self.assertIn("portlibs", errors[0])

    def test_portlibs_load_fails(self):
        errors, _ = check_link_map.check(GOOD + "LOAD /opt/devkitpro/portlibs/switch/lib/libmbedx509.a\n")
        self.assertTrue(any("portlibs" in e for e in errors))

    def test_missing_pinned_build_fails(self):
        errors, _ = check_link_map.check(GOOD.replace("_deps/mbedtls-build/library/libmbedcrypto.a(md.o)", "x.a(md.o)"))
        self.assertTrue(any("pinned" in e for e in errors))


if __name__ == "__main__":
    unittest.main()
