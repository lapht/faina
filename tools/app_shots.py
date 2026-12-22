#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Opens every screen of the PC app and saves screenshots (PNG), for review.

Starts fake services on 127.0.0.1 (Telnet, FTP, SSH, HTTP), runs the app under a
virtual X server with FAINA_SHOTS set, so the app's own tour (app/source/ui/shots.cpp)
scans them and visits each screen, then converts the frames to PNG.

Usage: tools/app_shots.py build/app/app/faina OUT_DIR [--locale en-US|it ...] [--lessons]
Needs: Xvfb and Mesa (software OpenGL). Talks only to 127.0.0.1.
"""
import argparse
import os
import shutil
import socket
import socketserver
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib


class Quiet(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = True

    def handle_error(self, request, client_address):
        pass


def server(fn):
    class H(socketserver.BaseRequestHandler):
        def handle(self):
            self.request.settimeout(5)
            try:
                fn(self.request)
            except OSError:
                pass
    s = Quiet(("127.0.0.1", 0), H)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    return s


def http(sock):
    data = b""
    while b"\r\n\r\n" not in data:
        chunk = sock.recv(4096)
        if not chunk:
            return
        data += chunk
    sock.sendall(b"HTTP/1.1 200 OK\r\nServer: nginx/1.18.0\r\nX-Powered-By: PHP/7.4.3\r\nContent-Length: 2\r\n\r\nok")


def ppm_to_png(src, dst):
    with open(src, "rb") as f:
        assert f.readline().strip() == b"P6"
        w, h = map(int, f.readline().split())
        f.readline()
        raw = f.read()
    rows = b"".join(b"\x00" + raw[y * w * 3:(y + 1) * w * 3] for y in range(h))
    def chunk(t, d):
        c = t + d
        return struct.pack(">I", len(d)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")
    with open(dst, "wb") as f:
        f.write(png)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("app")
    ap.add_argument("out")
    ap.add_argument("--locale", action="append", default=None)
    ap.add_argument("--lessons", action="store_true", help="every lesson, scrolled page by page, instead of the tour")
    args = ap.parse_args()
    locales = args.locale or ["en-US", "it"]
    servers = [
        server(lambda s: s.sendall(b"\xff\xfd\x18\xff\xfd\x20\xff\xfb\x01")),
        server(lambda s: s.sendall(b"220 (vsFTPd 3.0.5)\r\n")),
        server(lambda s: s.sendall(b"SSH-2.0-OpenSSH_9.6p1\r\n")),
        server(http),
    ]
    ports = ",".join(str(s.server_address[1]) for s in servers)
    display = ":%d" % (90 + os.getpid() % 9)
    xvfb = subprocess.Popen(["Xvfb", display, "-screen", "0", "1280x720x24", "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.5)
    failed = False
    try:
        for loc in locales:
            work = tempfile.mkdtemp(prefix="faina-shots-")
            data = tempfile.mkdtemp(prefix="faina-data-")
            env = dict(os.environ, DISPLAY=display, LIBGL_ALWAYS_SOFTWARE="1", FAINA_SHOTS=work, FAINA_DATA_DIR=data,
                       FAINA_LOCALE=loc, FAINA_SCAN_TARGET="127.0.0.1/32", FAINA_GATEWAY="127.0.0.1",
                       FAINA_SCAN_PORTS=ports)
            if args.lessons:
                env["FAINA_SHOTS_LESSONS"] = "1"
            cmd = [os.path.abspath(args.app)]
            if shutil.which("dbus-run-session"):  # borealis asks the session bus for a screensaver inhibitor
                cmd = ["dbus-run-session", "--"] + cmd
            p = subprocess.run(cmd, env=env, cwd=os.path.dirname(os.path.abspath(args.app)),
                               capture_output=True, text=True, timeout=240)
            if "TOUR DONE" not in p.stdout:
                print(p.stdout[-3000:], p.stderr[-3000:], file=sys.stderr)
                failed = True
            dest = os.path.join(args.out, loc)
            os.makedirs(dest, exist_ok=True)
            for n in sorted(os.listdir(work)):
                if n.endswith(".ppm"):
                    ppm_to_png(os.path.join(work, n), os.path.join(dest, n[:-4] + ".png"))
            print(f"{loc}: {len(os.listdir(dest))} screenshots in {dest}")
            shutil.rmtree(work)
            shutil.rmtree(data)
    finally:
        xvfb.terminate()
        for s in servers:
            s.shutdown()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
