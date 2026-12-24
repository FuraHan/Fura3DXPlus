#!/usr/bin/env python3
"""python3 test_serve.py: serve.py's answers and its players' network."""
import asyncio
import os
import tempfile

import websockets
from websockets.asyncio.client import connect

import serve


async def get(port, path, *head):
    r, w = await asyncio.open_connection("127.0.0.1", port)
    w.write("\r\n".join([f"GET {path} HTTP/1.1", f"Host: 127.0.0.1:{port}", *head, "", ""]).encode())
    raw = await r.read()
    w.close()
    top, body = raw.split(b"\r\n\r\n", 1)
    return int(top.split()[1]), top.decode().lower(), body


async def nothing(ws):
    try:
        return await asyncio.wait_for(ws.recv(), 0.2)
    except asyncio.TimeoutError:
        return None


def num(ip):
    return bytes(map(int, ip.split(".")))


async def main():
    with tempfile.TemporaryDirectory() as d:
        site, data = os.path.join(d, "site"), os.path.join(d, "d.zip")
        os.mkdir(site)
        for path, b in ((os.path.join(site, "index.html"), b"hello" * 100), (os.path.join(site, "a.wasm"), b"\0asm"), (data, bytes(range(256)) * 10), (os.path.join(d, "secret"), b"no")):
            with open(path, "wb") as f:
                f.write(b)
        host = serve.Host(site, data)
        async with host.listen("127.0.0.1", 0) as s, serve.Host(site).listen("127.0.0.1", 0) as s2:
            port, port2 = (x.sockets[0].getsockname()[1] for x in (s, s2))
            code, top, body = await get(port, "/?play&x=1")
            assert code == 200 and body == b"hello" * 100 and "cross-origin-embedder-policy: require-corp" in top and "cross-origin-opener-policy: same-origin" in top
            tag = top.split("etag: ")[1].split("\r")[0]
            assert (await get(port, "/", f"If-None-Match: {tag}"))[0] == 304
            assert "content-encoding: gzip" in (await get(port, "/", "Accept-Encoding: gzip"))[1]
            assert "application/wasm" in (await get(port, "/a.wasm"))[1]
            for bad in ("/../secret", "/%2e%2e/secret", "//etc/passwd", "/site", "/.", "/.."):
                assert (await get(port, bad))[0] == 404, bad
            serve.PIECE = 1000
            # the data: pieces only, and only from a host that was told to
            code, top, body = await get(port, "/data.zip", "Range: bytes=256-259")
            assert code == 206 and body == b"\0\1\2\3" and "bytes 256-259/2560" in top
            assert (await get(port, "/data.zip", "Range: bytes=2550-9999"))[2] == bytes(range(246, 256))
            for bad in ([], ["Range: bytes=9999-99999"], ["Range: bytes=5-1"], ["Range: bytes=0-1000"], ["Range: bytes=-5"]):
                code, top, body = await get(port, "/data.zip", *bad)
                assert code == 416 and not body, bad
            assert (await get(port, "/host.json"))[2] == b'{"data": 2560}'
            assert (await get(port2, "/data.zip", "Range: bytes=0-3"))[0] == 404 and (await get(port2, "/host.json"))[2] == b'{"data": 0}'

            # the network
            secrets = iter(range(1000))
            room = lambda p, me=None: connect(f"ws://127.0.0.1:{p}/room?{me or next(secrets)}", origin=f"http://127.0.0.1:{p}")
            for origin in ("http://evil.example", None):
                try:
                    async with connect(f"ws://127.0.0.1:{port}/room", origin=origin):
                        raise AssertionError("a foreign page got in")
                except websockets.InvalidStatus as e:
                    assert e.response.status_code == 403
            async with room(port) as a, room(port) as b, room(port) as c, room(port2) as other:
                ia, ib, ic, _ = [await x.recv() for x in (a, b, c, other)]
                assert len({ia, ib, ic}) == 3 and all(i.startswith("10.73.") for i in (ia, ib, ic))
                ports = b"\x69\x87\xc3\x50"
                await a.send(num(ib) + ports + b"to b")
                assert await b.recv() == num(ia) + ports + b"to b" and await nothing(c) is None
                await b.send(num("10.73.255.255") + ports + b"who hosts?")
                assert await a.recv() == await c.recv() == num(ib) + ports + b"who hosts?" and await nothing(b) is None and await nothing(other) is None
                await a.send(num("10.73.0.1") + ports + b"nobody"), await a.send("text"), await a.send(b"short"), await a.send(num("8.8.8.8") + ports + b"out")
                assert await nothing(b) is None and await nothing(c) is None
                for _ in range(serve.RATE + 1500):
                    await a.send(num(ib) + ports + b"flood")
                got = 0
                while await nothing(b):
                    got += 1
                assert serve.RATE // 2 < got <= serve.RATE * 2, got  # (two seconds' worth at the most)
                await c.send(num(ib) + ports + b"x" * 1501)
                try:
                    await c.recv()
                    raise AssertionError("too long, and still here")
                except websockets.ConnectionClosed:
                    pass
                await asyncio.sleep(1.1)
                await a.send(num(ic) + ports + b"gone"), await a.send(num(ib) + ports + b"still")
                assert (await b.recv())[8:] == b"still"
                # back with the same secret: the same address, and the packets go to the new connection
                async with room(port, "me") as d, room(port, "me") as e:
                    ie = await e.recv()
                    assert await d.recv() == ie
                    await asyncio.sleep(1.1)
                    await a.send(num(ie) + ports + b"again")
                    assert (await e.recv())[8:] == b"again" and len(host.room) == 3
                many = [await room(port, f"m{i}").__aenter__() for i in range(serve.PLAYERS - 2)]
                assert len({await m.recv() for m in many} | {ia, ib}) == serve.PLAYERS
                try:
                    async with room(port):
                        raise AssertionError("one too many")
                except websockets.InvalidStatus as x:
                    assert x.response.status_code == 503
                for m in many:
                    await m.close()
            await asyncio.sleep(0.1)
            assert not host.room
    print("ok")


asyncio.run(asyncio.wait_for(main(), 20))
