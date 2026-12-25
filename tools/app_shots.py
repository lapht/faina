#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Opens every screen of the PC app and saves screenshots (PNG), for review.

Starts fake services on 127.0.0.1 (Telnet, FTP, SSH, HTTP), runs the app under a
virtual X server with FAINA_SHOTS set, so the app's own tour (app/source/ui/shots.cpp)
scans them and visits each screen, then converts the frames to PNG.

Usage: tools/app_shots.py build/app/app/faina OUT_DIR [--locale en-US|it ...] [--lessons | --ui-check]

--ui-check runs FAINA_UI_CHECK instead: back, modals and list rebuilds on the case
log, trust ledger, guest test and USB Studio, checking the focus after each step (no
screenshots), and a ten-line script written, checked and simulated in the studio with
buttons only and with touch only (#21; taps, swipes and text through xdotool). Use it
with the app-asan preset: a dangling focus is a heap-use-after-free there.
Needs: Xvfb, Mesa (software OpenGL) and xdotool. Talks only to 127.0.0.1.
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


ROUTER_DESC = (b'<?xml version="1.0"?><root xmlns="urn:schemas-upnp-org:device-1-0"><device>'
               b'<deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType>'
               b'<friendlyName>Test router</friendlyName><manufacturer>Faina tests</manufacturer><modelName>FR-1</modelName>'
               b'<serialNumber>SN-TEST-0001</serialNumber><presentationURL>/admin/</presentationURL>'
               b'<serviceList><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>'
               b'<controlURL>/ctl</controlURL></service></serviceList></device></root>')
ROUTER_ENTRIES = [(8080, "TCP", "127.0.0.1", 80, "Web camera", 0), (3389, "TCP", "127.0.0.1", 3389, "Remote desktop", 0),
                  (3074, "UDP", "127.0.0.1", 3074, "Game console", 3600)]


def router(sock):
    """A fake UPnP router: description and GetGenericPortMappingEntry, read only."""
    data = b""
    while b"\r\n\r\n" not in data:
        chunk = sock.recv(4096)
        if not chunk:
            return
        data += chunk
    head, _, body = data.partition(b"\r\n\r\n")
    length = 0
    for line in head.split(b"\r\n"):
        if line.lower().startswith(b"content-length:"):
            length = int(line.split(b":")[1])
    while len(body) < length:
        chunk = sock.recv(4096)
        if not chunk:
            break
        body += chunk
    if head.startswith(b"GET"):
        reply, status = ROUTER_DESC, b"200 OK"
    else:
        i = int(body.split(b"<NewPortMappingIndex>")[1].split(b"<")[0])
        if i < len(ROUTER_ENTRIES):
            e = ROUTER_ENTRIES[i]
            reply = ("<s:Envelope xmlns:s='http://schemas.xmlsoap.org/soap/envelope/'><s:Body>"
                     "<u:GetGenericPortMappingEntryResponse xmlns:u='urn:schemas-upnp-org:service:WANIPConnection:1'>"
                     "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>%s</NewProtocol>"
                     "<NewInternalPort>%d</NewInternalPort><NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled>"
                     "<NewPortMappingDescription>%s</NewPortMappingDescription><NewLeaseDuration>%d</NewLeaseDuration>"
                     "</u:GetGenericPortMappingEntryResponse></s:Body></s:Envelope>"
                     % (e[0], e[1], e[3], e[2], e[4], e[5])).encode()
            status = b"200 OK"
        else:
            reply = (b"<s:Envelope xmlns:s='http://schemas.xmlsoap.org/soap/envelope/'><s:Body><s:Fault><detail>"
                     b"<UPnPError><errorCode>713</errorCode></UPnPError></detail></s:Fault></s:Body></s:Envelope>")
            status = b"500 Internal Server Error"
    sock.sendall(b"HTTP/1.1 " + status + b"\r\nContent-Type: text/xml\r\nContent-Length: " + str(len(reply)).encode() +
                 b"\r\nConnection: close\r\n\r\n" + reply)


def ssdp_responder(http_port):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", 0))

    def loop():
        while True:
            try:
                data, addr = sock.recvfrom(4096)
            except OSError:
                return
            if b"M-SEARCH" in data:
                sock.sendto(("HTTP/1.1 200 OK\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n"
                             "USN: uuid:shots::urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n"
                             "LOCATION: http://127.0.0.1:%d/desc.xml\r\n\r\n" % http_port).encode(), addr)
    threading.Thread(target=loop, daemon=True).start()
    return sock


def dns_name(dotted):
    out = b""
    for label in dotted.split("."):
        out += bytes([len(label.encode())]) + label.encode()
    return out + b"\x00"


def mdns_responder():
    """Answers every mDNS question with one invented printer: PTR, SRV, TXT and A."""
    def rr(name, rtype, rdata):
        return dns_name(name) + struct.pack(">HHIH", rtype, 1, 120, len(rdata)) + rdata
    inst = "Anna's Printer._ipp._tcp.local"
    txt = b"".join(bytes([len(t)]) + t for t in [b"txtvers=1", b"ty=Faina Test Printer 9000", b"note=Anna's study",
                                                 b"adminurl=http://127.0.0.1/admin", b"UUID=00000000-0000-4000-8000-000000000001"])
    records = [rr("_services._dns-sd._udp.local", 12, dns_name("_ipp._tcp.local")),
               rr("_ipp._tcp.local", 12, dns_name(inst)),
               rr(inst, 33, struct.pack(">HHH", 0, 0, 631) + dns_name("Annas-Printer.local")),
               rr(inst, 16, txt),
               rr("Annas-Printer.local", 1, bytes([127, 0, 0, 1]))]
    reply = struct.pack(">HHHHHH", 0, 0x8400, 0, len(records), 0, 0) + b"".join(records)
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", 0))

    def loop():
        while True:
            try:
                _, addr = sock.recvfrom(4096)
            except OSError:
                return
            sock.sendto(reply, addr)
    threading.Thread(target=loop, daemon=True).start()
    return sock


def resolver(table, rewrite_nx):
    """A fake DNS resolver on loopback: answers A questions from `table`, NXDOMAIN (or a
    rewritten address when `rewrite_nx`) for anything else."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", 0))

    def loop():
        while True:
            try:
                data, addr = sock.recvfrom(4096)
            except OSError:
                return
            if len(data) < 17:
                continue
            labels, i = [], 12
            while data[i]:
                labels.append(data[i + 1:i + 1 + data[i]].decode(errors="replace"))
                i += 1 + data[i]
            question = data[12:i + 5]
            name = ".".join(labels).lower()
            ip = table.get(name) or ("198.51.100.77" if rewrite_nx else None)
            flags = 0x8180 if ip else 0x8183
            answer = b""
            if ip:
                answer = b"\xc0\x0c" + struct.pack(">HHIH", 1, 1, 300, 4) + bytes(int(x) for x in ip.split("."))
            sock.sendto(data[:2] + struct.pack(">HHHHH", flags, 1, 1 if ip else 0, 0, 0) + question + answer, addr)
    threading.Thread(target=loop, daemon=True).start()
    return sock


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
    ap.add_argument("--ui-check", nargs="?", const="all", default=None, metavar="SECTIONS",
                    help="focus checks after back, modals and rebuilds, instead of the tour (all, or cases,trust,guest)")
    args = ap.parse_args()
    locales = args.locale or ["en-US", "it"]
    servers = [
        server(lambda s: s.sendall(b"\xff\xfd\x18\xff\xfd\x20\xff\xfb\x01")),
        server(lambda s: s.sendall(b"220 (vsFTPd 3.0.5)\r\n")),
        server(lambda s: s.sendall(b"SSH-2.0-OpenSSH_9.6p1\r\n")),
        server(http),
    ]
    ports = ",".join(str(s.server_address[1]) for s in servers)
    upnp = server(router)
    ssdp = ssdp_responder(upnp.server_address[1])
    mdns = mdns_responder()
    dns_local = resolver({"nas.home.arpa": "10.0.0.20", "www.example.com": "192.0.2.80"}, True)
    dns_other = resolver({"www.example.com": "192.0.2.81"}, False)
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
                       FAINA_SCAN_PORTS=ports, FAINA_SSDP_ADDR="127.0.0.1:%d" % ssdp.getsockname()[1],
                       FAINA_MDNS_ADDR="127.0.0.1:%d" % mdns.getsockname()[1],
                       FAINA_DNS="127.0.0.1:%d" % dns_local.getsockname()[1],
                       FAINA_DNS_OTHER="127.0.0.1:%d" % dns_other.getsockname()[1])
            if args.lessons:
                env["FAINA_SHOTS_LESSONS"] = "1"
            if args.ui_check:
                env["FAINA_UI_CHECK"] = args.ui_check
                env.setdefault("ASAN_OPTIONS", "detect_leaks=0")  # borealis and Mesa leak at exit
            cmd = [os.path.abspath(args.app)]
            if shutil.which("dbus-run-session"):  # borealis asks the session bus for a screensaver inhibitor
                cmd = ["dbus-run-session", "--"] + cmd
            p = subprocess.run(cmd, env=env, cwd=os.path.dirname(os.path.abspath(args.app)),
                               capture_output=True, text=True, timeout=480 if args.ui_check else 240)
            if "TOUR DONE" not in p.stdout or (args.ui_check and "UI CHECK PASSED" not in p.stdout):
                print(p.stdout[-3000:], p.stderr[-20000:], file=sys.stderr)
                failed = True
            if args.ui_check:
                print("\n".join(l for l in p.stdout.splitlines() if l.startswith("UI CHECK")))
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
        for s in servers + [upnp]:
            s.shutdown()
        ssdp.close()
        mdns.close()
        dns_local.close()
        dns_other.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
