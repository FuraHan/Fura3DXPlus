#!/usr/bin/env python3
"""The web build's host: the page, and the network between the players who opened it (each host is a LAN of its own). Needs: pip install websockets

  python3 serve.py                              this computer only: http://localhost:23872
  python3 serve.py --lan                        other devices in the house too, over https with a certificate of our own
  python3 serve.py --lan --data build/packed.zip   ... and hands them the game data. YOUR OWN DEVICES ONLY: it is the arcade game's, never offer it in public
"""
import argparse
import asyncio
import gzip
import hashlib
import ipaddress
import json
import os
import re
import socket
import ssl
import struct
import subprocess
import time
from urllib.parse import urlsplit

from websockets.asyncio.server import serve
from websockets.datastructures import Headers
from websockets.exceptions import ConnectionClosed
from websockets.http11 import Response

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = 23872  # (3872 is FURA on a phone's keys; 23872 is registered to nobody and below the ports Linux gives out by itself)
TYPES = {".html": "text/html; charset=utf-8", ".js": "text/javascript", ".wasm": "application/wasm", ".json": "application/json"}
PIECE = 16 << 20  # the most of the data file in one answer
NET = 10 << 24 | 73 << 16  # the players' made-up addresses: 10.73.x.y
ALL = NET | 0xFFFF
PLAYERS, PACKET, RATE, WAITING = 64, 1500, 2000, 16 << 10  # players; bytes a packet; packets a second from one; bytes waiting for one before packets to it are lost


class Host:
    def __init__(self, site, data=None):
        self.site, self.data, self.room, self.kept = site, data, {}, {}

    # ---- the page and the data ----
    def file(self, name, wanted, zipped):
        path = os.path.join(self.site, name)
        at = os.stat(path).st_mtime_ns
        if self.kept.get(name, (0,))[0] != at:
            with open(path, "rb") as f:
                body = f.read()
            self.kept[name] = at, body, gzip.compress(body, 6), '"' + hashlib.sha256(body).hexdigest()[:16] + '"'
        _, body, small, tag = self.kept[name]
        head = {"ETag": tag, "Content-Type": TYPES.get(os.path.splitext(name)[1], "application/octet-stream"), "Vary": "Accept-Encoding"}
        if wanted == tag:
            return answer(304, head)
        return answer(200, head | {"Content-Encoding": "gzip"}, small) if zipped else answer(200, head, body)

    def piece(self, asked):
        size = os.path.getsize(self.data)
        m = re.fullmatch(r"bytes=(\d{1,15})-(\d{1,15})", asked)
        a, b = (int(m[1]), min(int(m[2]), size - 1)) if m else (1, 0)
        if a > b or b - a >= PIECE:
            return answer(416, {"Content-Range": f"bytes */{size}"})
        with open(self.data, "rb") as f:
            f.seek(a)
            return answer(206, {"Content-Range": f"bytes {a}-{b}/{size}", "Content-Type": "application/zip"}, f.read(b - a + 1), "no-store")

    async def request(self, ws, request):
        """A plain request answered; None: /room, the WebSocket."""
        path, h = urlsplit(request.path).path, request.headers
        if path == "/room" and h.get("Upgrade", "").lower() == "websocket":
            if urlsplit(h.get("Origin", "")).netloc != h.get("Host"):  # (another site's page in a player's browser)
                return answer(403)
            return answer(503) if len(self.room) >= PLAYERS else None
        if path == "/host.json":
            return answer(200, {"Content-Type": TYPES[".json"]}, json.dumps({"data": os.path.getsize(self.data) if self.data else 0}).encode(), "no-store")
        if path == "/data.zip" and self.data:
            return await asyncio.to_thread(self.piece, h.get("Range", ""))
        name = path[1:] or "index.html"
        if name not in os.listdir(self.site):  # (the folder's own files, nothing else)
            return answer(404)
        return self.file(name, h.get("If-None-Match"), "gzip" in h.get("Accept-Encoding", ""))

    # ---- the players' network: a packet is address (4 bytes), port to, port from, then the game's own bytes ----
    async def player(self, ws):
        # the address comes from the page's own secret (/room?SECRET), so one that lost its connection comes back as the same player, even to a host started anew
        secret = hashlib.sha256(urlsplit(ws.request.path).query.encode()).digest()
        a, b = secret[0] % 254, secret[1] % 254
        while (me := NET | a + 1 << 8 | b + 1) in self.room and self.room[me].secret != secret:
            a, b = (a + (b == 253)) % 254, (b + 1) % 254
        old, ws.secret = self.room.get(me), secret
        self.room[me] = ws
        if old:
            asyncio.ensure_future(old.close())
        sender, second, n = struct.pack(">I", me), 0, 0
        print(f"player {ipaddress.ip_address(me)} is here ({len(self.room)})", flush=True)
        try:
            await ws.send(str(ipaddress.ip_address(me)))
            async for p in ws:
                now = int(time.monotonic())
                second, n = now, n + 1 if now == second else 1
                if isinstance(p, str) or not 8 < len(p) <= PACKET + 8 or n > RATE:
                    continue
                to = int.from_bytes(p[:4], "big")
                p = sender + p[4:]  # (who sent it is for this host to say)
                for other in [w for a, w in self.room.items() if a != me] if to == ALL else filter(None, [self.room.get(to)]):
                    if other.transport.get_write_buffer_size() < WAITING:  # (a slow one: lost, as on a real network; late race packets are worth nothing)
                        asyncio.ensure_future(quiet(other.send(p)))
        except ConnectionClosed:  # (gone without a word: a phone out of reach)
            pass
        finally:
            if self.room.get(me) is ws:
                del self.room[me]
            print(f"player {ipaddress.ip_address(me)} left ({len(self.room)})", flush=True)

    def listen(self, address, port, tls=None):
        return serve(self.player, address, port, ssl=tls, process_request=self.request, compression=None, max_size=PACKET + 8, open_timeout=120, close_timeout=5, server_header=None)


async def quiet(sending):
    try:
        await sending
    except ConnectionClosed:  # (they left meanwhile)
        pass


def answer(code, head={}, body=b"", cache="no-cache"):
    # (the two Cross-Origin lines: a browser gives threads and shared memory only to a page with them)
    h = Headers({"Cross-Origin-Opener-Policy": "same-origin", "Cross-Origin-Embedder-Policy": "require-corp", "Cross-Origin-Resource-Policy": "same-origin",
                 "X-Content-Type-Options": "nosniff", "Cache-Control": cache, "Content-Length": str(len(body)), "Connection": "close"} | head)
    return Response(code, {200: "OK", 206: "Partial Content", 304: "Not Modified"}.get(code, "Error"), h, body)


def lan_address():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.connect(("192.0.2.1", 9))  # (nothing is sent: it only asks which network the way out is on)
        return s.getsockname()[0]


def certificate(address):
    folder = os.path.join(HERE, "build", "cert")
    os.makedirs(folder, mode=0o700, exist_ok=True)
    key, cert = (os.path.join(folder, f"{address}.{e}") for e in ("key", "crt"))
    if not os.path.exists(cert) or subprocess.run(["openssl", "x509", "-checkend", "86400", "-noout", "-in", cert], capture_output=True).returncode:
        subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-days", "365", "-subj", "/CN=Fura3DXPlus Web",
                        "-addext", f"subjectAltName=IP:{address}", "-keyout", key, "-out", cert], check=True, capture_output=True, umask=0o077)
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(cert, key)
    return tls


async def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--port", type=int, default=PORT)
    p.add_argument("--lan", nargs="?", const="", metavar="ADDRESS", help="other devices too, on this computer's address (found by itself)")
    p.add_argument("--data", metavar="ZIP", help="hand out this game data: your own devices only")
    p.add_argument("--site", default=os.path.join(HERE, "build", "site"))
    a = p.parse_args()
    if a.data and not os.path.isfile(a.data):
        p.error(f"no file {a.data}")
    host = Host(a.site, a.data)
    try:
        async with host.listen("127.0.0.1", a.port):
            print(f"this computer:  http://localhost:{a.port}/", flush=True)
            if a.lan is None:
                await asyncio.Future()
            address = a.lan or lan_address()
            async with host.listen(address, a.port, certificate(address)):
                url = f"https://{address}:{a.port}/"
                print(f"other devices:  {url}   (the browser warns once: the certificate is our own. Advanced, Proceed)", flush=True)
                if a.data:
                    print("Anyone on this network can take the game data while this runs: stop it when you are done.", flush=True)
                try:
                    subprocess.run(["qrencode", "-t", "ANSIUTF8", "-m", "1", url])
                except OSError:
                    pass  # (no qrencode: the address is above)
                await asyncio.Future()
    except OSError as e:
        raise SystemExit(f"port {a.port}: {e.strerror or e} (is another serve.py running? --port N takes another)")


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        pass
