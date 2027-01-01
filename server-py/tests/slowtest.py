# a client that sends its body slowly does not keep the others waiting; the address behind a proxy is the proxy's own entry
import os, socket, sys, time, urllib.request
from urllib.parse import urlsplit
BASE = os.environ.get("S3DX_URL", "http://127.0.0.1:8791")
u = urlsplit(BASE)
ok = True
def check(what, got, want):
    global ok; ok &= got == want; print(("ok  " if got == want else "BAD ") + what, got)
s = socket.create_connection((u.hostname, u.port or 80))
s.sendall(b"POST /api/hello HTTP/1.1\r\nHost: x\r\nAuthorization: Card " + b"a" * 64 + b"\r\nX-S3DX-Build: 180\r\nContent-Length: 50\r\n\r\n{")
time.sleep(0.5)
t = time.monotonic()
urllib.request.urlopen(BASE + "/api/info", timeout=20).read()
t = time.monotonic() - t
check("the others are answered at once (%.3f s)" % t, t < 1, True)
s.settimeout(20)
check("the slow one is told so", s.recv(100).split(b"\r\n")[0].split(b" ")[1], b"408")
if u.hostname == "127.0.0.1":  # (our own server: its code is beside us)
    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    from email.message import Message
    import s3dx_server as S
    def ip(trust, *fwd):
        h = S.Handler.__new__(S.Handler)
        h.app = type("A", (), {"cfg": {"trust_proxy": trust}})
        h.client_address = ("10.0.0.1", 1)
        h.headers = Message()
        for f in fwd: h.headers["X-Forwarded-For"] = f
        return h.client_ip()
    check("the proxy's entry counts", ip(True, "1.2.3.4, 5.6.7.8"), "5.6.7.8")
    check("... in a second header too", ip(True, "1.2.3.4", "5.6.7.8"), "5.6.7.8")
    check("no proxy: the header is ignored", ip(False, "1.2.3.4"), "10.0.0.1")
print("ALL OK" if ok else "SOME FAILED")
