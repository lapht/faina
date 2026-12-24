#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""End-to-end test: runs faina-cli against fake servers on 127.0.0.1.

Nothing here contacts another host. Certificates are generated at runtime by
faina-testcert, so no private key lives in the repository.
"""
import argparse
import json
import os
import socket
import socketserver
import ssl
import subprocess
import sys
import tempfile
import threading
import unittest

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
ARGS = None
CERTS = None
SERVERS = {}


class Quiet(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = True

    def handle_error(self, request, client_address):
        pass


def tcp_server(handler_fn, tls_context=None):
    class Handler(socketserver.BaseRequestHandler):
        def handle(self):
            sock = self.request
            sock.settimeout(3)
            if tls_context is not None:
                try:
                    sock = tls_context.wrap_socket(sock, server_side=True)
                except (ssl.SSLError, OSError):
                    return
            try:
                handler_fn(sock)
            except OSError:
                pass

    srv = Quiet(("127.0.0.1", 0), Handler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv


def udp_server(reply_fn):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", 0))

    def loop():
        while True:
            try:
                data, addr = sock.recvfrom(9000)
            except OSError:
                return
            out = reply_fn(data)
            if out:
                sock.sendto(out, addr)

    threading.Thread(target=loop, daemon=True).start()
    return sock


def read_request(sock):
    data = b""
    while b"\r\n\r\n" not in data and len(data) < 65536:
        chunk = sock.recv(4096)
        if not chunk:
            break
        data += chunk
    return data


def http_reply(headers):
    def fn(sock):
        read_request(sock)
        sock.sendall(("HTTP/1.1 " + headers + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n").encode())
    return fn


def tls_context(name, only13=False):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(os.path.join(CERTS, name + ".crt"), os.path.join(CERTS, name + ".key"))
    if only13:
        ctx.minimum_version = ssl.TLSVersion.TLSv1_3
    return ctx


def tls10_only(sock):
    """Answers a TLS 1.0 ClientHello with a TLS 1.0 ServerHello, anything else with an alert."""
    data = sock.recv(4096)
    if len(data) < 11:
        return
    legacy = (data[9] << 8) | data[10]
    if legacy == 0x0301 and b"\x00\x2b" not in data[43:]:
        body = b"\x03\x01" + b"\x22" * 32 + b"\x00" + b"\x00\x2f" + b"\x00"
        hs = b"\x02\x00\x00" + bytes([len(body)]) + body
        sock.sendall(b"\x16\x03\x01\x00" + bytes([len(hs)]) + hs)
    else:
        sock.sendall(b"\x15\x03\x01\x00\x02\x02\x46")


def mdns_reply(q):
    if len(q) < 12:
        return None
    r = b"\x00\x00\x84\x00\x00\x00\x00\x02\x00\x00\x00\x00"
    r += b"\x09_services\x07_dns-sd\x04_udp\x05local\x00" + b"\x00\x0c\x00\x01\x00\x00\x00\x78\x00\x11"
    r += b"\x04_ipp\x04_tcp\x05local\x00"
    r += b"\x0bfake-device\x05local\x00" + b"\x00\x01\x80\x01\x00\x00\x00\x78\x00\x04" + b"\x7f\x00\x00\x01"
    return r


def ssdp_reply(q):
    if not q.startswith(b"M-SEARCH"):
        return None
    return b"HTTP/1.1 200 OK\r\nST: upnp:rootdevice\r\nSERVER: FakeOS/1.0 UPnP/1.1 FainaTest/0.1\r\nUSN: uuid:test\r\n\r\n"


def setUpModule():
    global CERTS
    CERTS = tempfile.mkdtemp(prefix="faina-certs-")
    subprocess.run([ARGS.testcert, CERTS], check=True)
    SERVERS["ssh"] = tcp_server(lambda s: s.sendall(b"SSH-2.0-OpenSSH_9.6p1 Ubuntu-3ubuntu13\r\n"))
    SERVERS["ftp"] = tcp_server(lambda s: s.sendall(b"220 (vsFTPd 3.0.5)\r\n"))
    SERVERS["telnet"] = tcp_server(lambda s: s.sendall(b"\xff\xfd\x18\xff\xfd\x20\xff\xfb\x01"))
    SERVERS["http"] = tcp_server(http_reply("200 OK\r\nServer: nginx/1.18.0"))
    SERVERS["redirect"] = tcp_server(http_reply("301 Moved Permanently\r\nLocation: https://localhost/\r\nServer: nginx"))
    hardened = ("200 OK\r\nStrict-Transport-Security: max-age=31536000\r\n"
                "Content-Security-Policy: default-src 'self'; frame-ancestors 'self'\r\n"
                "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nSet-Cookie: sid=1; Secure; HttpOnly")
    SERVERS["https"] = tcp_server(http_reply(hardened), tls_context("good"))
    SERVERS["expired"] = tcp_server(http_reply("200 OK"), tls_context("expired"))
    SERVERS["wrongname"] = tcp_server(http_reply("200 OK"), tls_context("wrongname"))
    SERVERS["tls13"] = tcp_server(http_reply("200 OK"), tls_context("good", only13=True))
    SERVERS["tls10"] = tcp_server(tls10_only)
    SERVERS["mdns"] = udp_server(mdns_reply)
    SERVERS["ssdp"] = udp_server(ssdp_reply)


def port(name):
    s = SERVERS[name]
    return s.getsockname()[1] if isinstance(s, socket.socket) else s.server_address[1]


def cli(*args, lang="en-US", expect=0):
    with tempfile.NamedTemporaryFile(suffix=".json", delete=False) as f:
        out = f.name
    cmd = [ARGS.cli, "--quiet", "--lang", lang, "--json", out, *args]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=120)
    if p.returncode != expect:
        raise AssertionError(f"{cmd} exited {p.returncode}\nstdout:\n{p.stdout}\nstderr:\n{p.stderr}")
    report = None
    if os.path.getsize(out) > 0:
        with open(out, encoding="utf-8") as f:
            report = json.load(f)
    os.unlink(out)
    return p.stdout + p.stderr, report


def ids(report):
    return {f["id"] for f in report["findings"]}


class EndToEnd(unittest.TestCase):
    def test_scan_identifies_services_in_english_and_italian(self):
        ports = ",".join(str(port(n)) for n in ("ssh", "ftp", "telnet", "http", "https"))
        out, rep = cli("scan", "127.0.0.1", "--ports", ports)
        self.assertEqual(rep["schema_version"], 1)
        self.assertEqual(len(rep["ports"]["open"]), 5)
        svc = {s["port"]: s for s in rep["services"]}
        self.assertEqual(svc[port("ssh")]["service"], "ssh")
        self.assertEqual(svc[port("ssh")]["version"], "9.6p1")
        self.assertEqual(svc[port("ssh")]["confidence"], "high")
        self.assertEqual(svc[port("ftp")]["product"], "vsftpd")
        self.assertEqual(svc[port("telnet")]["service"], "telnet")
        self.assertEqual(svc[port("http")]["product"], "nginx")
        self.assertTrue(svc[port("https")]["tls"])
        for s in rep["services"]:
            self.assertTrue(s["evidence"], s)
        self.assertTrue({"telnet_open", "ftp_cleartext", "version_disclosed"} <= ids(rep))
        self.assertIn(f"Telnet is open on port {port('telnet')}", out)
        self.assertIn("Faina says:", out)

        out_it, rep_it = cli("scan", "127.0.0.1", "--ports", ports, lang="it")
        self.assertEqual(ids(rep), ids(rep_it))
        self.assertIn(f"Telnet aperto sulla porta {port('telnet')}", out_it)
        self.assertIn("Nel 2026. Coraggioso.", out_it)

    def test_http_checks(self):
        _, rep = cli("http", f"127.0.0.1:{port('http')}")
        self.assertEqual(rep["http"][0]["status"], 200)
        self.assertTrue({"http_no_https_redirect", "http_server_version", "http_csp_missing"} <= ids(rep))
        _, rep = cli("http", f"http://127.0.0.1:{port('redirect')}/")
        self.assertTrue(rep["http"][0]["redirects_to_https"])
        self.assertNotIn("http_no_https_redirect", ids(rep))
        out, rep = cli("http", f"https://localhost:{port('https')}/", lang="it")
        self.assertEqual(rep["http"][0]["status"], 200)
        self.assertFalse({"http_hsts_missing", "http_csp_missing", "http_cookie_insecure"} & ids(rep), ids(rep))
        self.assertIn("Stato: 200", out)

    def test_tls_good_certificate(self):
        _, rep = cli("tls", f"localhost:{port('https')}", "--ca-file", os.path.join(CERTS, "ca.crt"))
        t = rep["tls"][0]
        versions = {v["version"]: v["support"] for v in t["versions"]}
        self.assertEqual(versions["tls1.2"], "accepted")
        self.assertNotEqual(versions["ssl3.0"], "accepted")
        self.assertNotEqual(versions["tls1.0"], "accepted")
        c = t["certificate"]
        self.assertTrue(c["handshake_ok"])
        self.assertEqual(c["trust"], "trusted")
        self.assertTrue(c["name_matches"])
        self.assertIn("localhost", c["chain"][0]["dns_names"])
        self.assertIn("127.0.0.1", c["chain"][0]["ip_addresses"])
        # Fingerprints for the trust ledger (#30): the certificate's matches openssl's view of the PEM.
        import base64, hashlib, re
        with open(os.path.join(CERTS, "good.crt")) as f:
            pem = re.search(r"-----BEGIN CERTIFICATE-----(.*?)-----END CERTIFICATE-----", f.read(), re.S).group(1)
        self.assertEqual(c["chain"][0]["sha256"], hashlib.sha256(base64.b64decode(pem)).hexdigest())
        self.assertRegex(c["chain"][0]["spki_sha256"], "^[0-9a-f]{64}$")
        self.assertFalse({"tls_cert_expired", "tls_cert_name_mismatch", "tls_chain_untrusted", "tls_cert_self_signed",
                          "tls_ssl3_accepted", "tls_legacy_accepted"} & ids(rep), ids(rep))

    def test_tls13_only_server(self):
        # mbedTLS 3.6 with PSA (also in the Switch configuration, asan preset) must
        # read the certificate of a server that refuses TLS 1.2.
        _, rep = cli("tls", f"localhost:{port('tls13')}", "--ca-file", os.path.join(CERTS, "ca.crt"))
        t = rep["tls"][0]
        versions = {v["version"]: v["support"] for v in t["versions"]}
        self.assertEqual(versions["tls1.3"], "accepted")
        self.assertNotEqual(versions["tls1.2"], "accepted")
        c = t["certificate"]
        self.assertTrue(c["handshake_ok"], c)
        self.assertEqual(c["negotiated_version"], "TLSv1.3")
        self.assertEqual(c["trust"], "trusted")

    def test_mozilla_list_does_not_trust_the_test_ca(self):
        # The bundled Mozilla list is readable and, rightly, does not know the test CA.
        _, rep = cli("tls", f"localhost:{port('https')}", "--ca-file", os.path.join(ROOT, "data", "ca", "cacert.pem"),
                     "--no-versions")
        self.assertEqual(rep["tls"][0]["certificate"]["trust"], "untrusted")
        self.assertIn("tls_chain_untrusted", ids(rep))

    def test_tls_expired_self_signed(self):
        # 127.0.0.1 is local: self-signed is expected there and the chain is not reported twice.
        out, rep = cli("tls", f"localhost:{port('expired')}", "--ca-file", os.path.join(CERTS, "ca.crt"), "--no-versions")
        self.assertTrue({"tls_cert_expired", "tls_cert_self_signed_local"} <= ids(rep), ids(rep))
        self.assertFalse({"tls_cert_self_signed", "tls_chain_untrusted"} & ids(rep), ids(rep))
        self.assertIn("Certificate expired on 2021-01-01", out)
        out, _ = cli("tls", f"localhost:{port('expired')}", "--no-ca", "--no-versions", lang="it")
        self.assertIn("Certificato scaduto il 2021-01-01", out)

    def test_tls_name_mismatch(self):
        _, rep = cli("tls", f"localhost:{port('wrongname')}", "--ca-file", os.path.join(CERTS, "ca.crt"), "--no-versions")
        self.assertIn("tls_cert_name_mismatch", ids(rep))
        self.assertEqual(rep["tls"][0]["certificate"]["trust"], "trusted")

    def test_tls_legacy_version_detected_with_handmade_hello(self):
        _, rep = cli("tls", f"127.0.0.1:{port('tls10')}")
        versions = {v["version"]: v["support"] for v in rep["tls"][0]["versions"]}
        self.assertEqual(versions["tls1.0"], "accepted")
        self.assertEqual(versions["tls1.2"], "rejected")
        self.assertIn("tls_legacy_accepted", ids(rep))

    def test_discovery(self):
        out, rep = cli("discover", "127.0.0.1/32", "--mdns-addr", f"127.0.0.1:{port('mdns')}",
                       "--ssdp-addr", f"127.0.0.1:{port('ssdp')}", "--listen", "500")
        hosts = rep["discovery"]["hosts"]
        self.assertEqual(len(hosts), 1)
        h = hosts[0]
        self.assertTrue({"mdns", "ssdp"} <= set(h["methods"]), h)
        self.assertIn("_ipp._tcp.local", h["services"])
        self.assertIn("fake-device.local", h["names"])
        self.assertTrue({"upnp_present", "mdns_services"} <= ids(rep))
        if os.environ.get("FAINA_EXPECT_ICMP"):
            self.assertIn("icmp", h["methods"])
        _, rep = cli("discover", "127.0.0.1/32", "--no-icmp", "--no-mdns", "--no-ssdp")
        self.assertEqual(rep["discovery"]["hosts"][0]["methods"], ["tcp"])

    def test_policy_refuses_public_targets_without_authorization(self):
        out, _ = cli("scan", "8.8.8.8", expect=1)
        self.assertIn("--i-am-authorized", out)
        out, _ = cli("scan", "10.0.0.0/8", expect=1)
        self.assertIn("1024", out)
        out, _ = cli("scan", "203.0.113.0/24", lang="it", expect=1)
        self.assertIn("non fa parte della tua rete locale", out)

    def test_compare_two_saved_reports(self):
        # Two scans of loopback: the second one also checks the Telnet port (#29).
        d = tempfile.mkdtemp()
        before, after = os.path.join(d, "a.json"), os.path.join(d, "b.json")
        subprocess.run([ARGS.cli, "--quiet", "--json", before, "scan", "127.0.0.1", "--ports", str(port("ssh"))],
                       check=True, capture_output=True, timeout=120)
        subprocess.run([ARGS.cli, "--quiet", "--json", after, "scan", "127.0.0.1", "--ports",
                        f"{port('ssh')},{port('telnet')}"], check=True, capture_output=True, timeout=120)
        p = subprocess.run([ARGS.cli, "--json", "-", "compare", before, after], capture_output=True, text=True, timeout=60)
        self.assertEqual(p.returncode, 0, p.stderr)
        diff = json.loads(p.stdout)
        self.assertEqual(diff["schema"], "faina.compare")
        m = diff["matched"][0]
        self.assertEqual([o["port"] for o in m["opened"]], [port("telnet")])
        self.assertEqual(m["confidence"], "medium")  # same address only: likely, not certain
        self.assertIn("telnet_open", [f["id"] for f in m["findings_new"]])
        p = subprocess.run([ARGS.cli, "--lang", "it", "compare", before, after], capture_output=True, text=True, timeout=60)
        self.assertIn(f"la porta {port('telnet')} ora è aperta", p.stdout)
        with open(os.path.join(d, "bad.json"), "w") as f:
            f.write('{"schema": "faina.report", "schema_version": 7}')
        p = subprocess.run([ARGS.cli, "compare", before, os.path.join(d, "bad.json")], capture_output=True, text=True)
        self.assertEqual(p.returncode, 1)
        self.assertIn("version 7", p.stderr)

    def test_script_check_and_simulate(self):
        # USB Script Studio (#17-#19): the CLI only checks and simulates.
        d = tempfile.mkdtemp()
        good, bad = os.path.join(d, "good.txt"), os.path.join(d, "bad.ducky")
        with open(good, "w", encoding="utf-8") as f:
            f.write("# hello\nTYPE Ciao @\nPRESS CTRL+S\nWAIT 100\nTYPE ok\n")
        with open(bad, "w", encoding="utf-8") as f:
            f.write("STRING hi\nATTACKMODE HID\nFOO\n")
        p = subprocess.run([ARGS.cli, "script", "check", good], capture_output=True, text=True, timeout=60)
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertIn("No problems found.", p.stdout)
        p = subprocess.run([ARGS.cli, "--lang", "it", "script", "check", bad], capture_output=True, text=True, timeout=60)
        self.assertEqual(p.returncode, 1)
        self.assertIn("Riga 2", p.stdout)
        self.assertIn("Riga 3: comando sconosciuto", p.stdout)
        p = subprocess.run([ARGS.cli, "script", "simulate", good, "--layout", "it-IT"], capture_output=True, text=True, timeout=60)
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertIn("Ciao @[Ctrl+S]ok", p.stdout)
        self.assertIn("AltGr+Semicolon", p.stdout)
        p = subprocess.run([ARGS.cli, "script", "simulate", good, "--layout", "xx"], capture_output=True, text=True, timeout=60)
        self.assertEqual(p.returncode, 1)
        p = subprocess.run([ARGS.cli, "script", "layouts"], capture_output=True, text=True, timeout=60)
        self.assertIn("it-IT", p.stdout)

    def test_lessons_and_tools(self):
        p = subprocess.run([ARGS.cli, "--lang", "it", "lesson", "tls-versions"], capture_output=True, text=True)
        self.assertEqual(p.returncode, 0)
        self.assertIn("# Versioni di TLS", p.stdout)
        p = subprocess.run([ARGS.cli, "--lang", "it", "tool", "subnet", "192.168.1.77/26"], capture_output=True, text=True)
        self.assertIn("Host utilizzabili: 62", p.stdout)
        p = subprocess.run([ARGS.cli, "tool", "base64", "decode", "G1sySg=="], capture_output=True, text=True)
        self.assertEqual(p.stdout.strip(), "\\x1b[2J")  # control characters never reach the terminal


def main():
    global ARGS
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", required=True)
    parser.add_argument("--testcert", required=True)
    ARGS, rest = parser.parse_known_args()
    unittest.main(argv=[sys.argv[0], "-v", *rest])


if __name__ == "__main__":
    main()
