#!/usr/bin/env python3
"""The router's part of hosting online (src/nat.c) against a made-up router, in a network of its own (Linux, `unshare`): the real router is never asked.
    python3 test/nat_test.py
The router takes only lasting openings (error 725), or answers each request late. Closing a game must not wait for it, and a game hosted right after
another must keep its port open."""
import os, socket, struct, subprocess, sys, tempfile, threading, time
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MINE = "192.168.77.2"
DRIVER = r'''
#include "nat.h"
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int main(void) {
  char w[32]; double t;
  while (scanf("%31s", w) == 1) {
    t = now();
    if (!strcmp(w, "open")) nat_open(20000);
    if (!strcmp(w, "ready")) while (nat_status()->state == NAT_WORKING && now() - t < 30) usleep(20000);
    if (!strcmp(w, "close")) nat_close();
    if (!strcmp(w, "quit")) nat_quit();
    printf("%s %.3f state %d mapped %d ip %s\n", w, now() - t, nat_status()->state, nat_status()->mapped, nat_status()->ip);
    fflush(stdout);
  }
  return 0;
}
'''
calls, ports, slow, only_lasting = [], {}, 0.0, False


def http(c):
    d = c.recv(8192).decode()
    while "Content-Length:" in d and len(d.split("\r\n\r\n", 1)[1]) < int(d.split("Content-Length:")[1].split("\r\n")[0]):
        d += c.recv(8192).decode()
    code, body = "200 OK", ""
    if d.startswith("GET"):
        body = ("<root><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>"
                "<controlURL>/ctl</controlURL></service></root>")
    else:
        what = d.split('#')[1].split('"')[0]
        time.sleep(slow)
        port = d.split("<NewExternalPort>")[1].split("<")[0] if "<NewExternalPort>" in d else ""
        lease = d.split("<NewLeaseDuration>")[1].split("<")[0] if "<NewLeaseDuration>" in d else ""
        calls.append((what, lease))
        if what == "AddPortMapping" and only_lasting and lease != "0":
            code, body = "500 Internal Server Error", "<errorCode>725</errorCode><errorDescription>OnlyPermanentLeasesSupported</errorDescription>"
        elif what == "AddPortMapping":
            ports[port] = lease
        elif what == "DeletePortMapping":
            ports.pop(port, None)
        else:
            body = "<NewExternalIPAddress>203.0.113.9</NewExternalIPAddress>"
    try:
        c.sendall(("HTTP/1.1 %s\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s" % (code, len(body), body)).encode())
    except OSError:
        pass
    c.close()


def router():
    t = socket.socket()
    t.bind((MINE, 0))
    t.listen(8)
    u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    u.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    u.bind(("", 1900))
    u.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, struct.pack("4s4s", socket.inet_aton("239.255.255.250"), socket.inet_aton(MINE)))

    def ssdp():
        while True:
            _, a = u.recvfrom(2000)
            u.sendto(("HTTP/1.1 200 OK\r\nLOCATION: http://%s:%d/desc.xml\r\n\r\n" % (MINE, t.getsockname()[1])).encode(), a)

    def web():
        while True:
            threading.Thread(target=http, args=(t.accept()[0],), daemon=True).start()
    threading.Thread(target=ssdp, daemon=True).start()
    threading.Thread(target=web, daemon=True).start()


def main():
    global slow, only_lasting
    if os.environ.get("NAT_TEST_NS") != "1":
        net = "ip link set lo up; ip link add d0 type dummy; ip addr add %s/24 dev d0; ip link set d0 up multicast on; ip route add default dev d0; exec \"$@\"" % MINE
        sys.exit(subprocess.call(["unshare", "-rn", "sh", "-c", net, "sh", sys.executable, os.path.abspath(__file__)], env=dict(os.environ, NAT_TEST_NS="1")))
    router()
    with tempfile.TemporaryDirectory() as d:
        open(d + "/d.c", "w").write(DRIVER)
        subprocess.check_call(["cc", "-g", "-fsanitize=address,undefined", "-I", ROOT + "/src", d + "/d.c", ROOT + "/src/nat.c", "-lpthread", "-o", d + "/d"])
        p = subprocess.Popen([d + "/d"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)

        def do(w):
            p.stdin.write(w + "\n")
            p.stdin.flush()
            r = p.stdout.readline().split()
            return float(r[1]), r
        do("open")
        _, r = do("ready")
        assert r[5] == "1" and r[7] == "203.0.113.9" and ports == {"20000": "7200"}, (r, ports)
        # a slow router: leaving does not wait, and the next game's port stays open
        slow = 1.5
        t, _ = do("close")
        assert t < 0.05, t
        do("open")
        _, r = do("ready")
        assert r[5] == "1" and ports == {"20000": "7200"}, (r, ports)
        assert [c[0] for c in calls] == ["AddPortMapping", "GetExternalIPAddress", "DeletePortMapping", "AddPortMapping", "GetExternalIPAddress"], calls
        # left while the port is being opened, twice, then the game closes: nothing stays open
        do("close"), do("open"), time.sleep(1.0), do("close"), do("open"), do("close")
        t, _ = do("quit")
        assert ports == {}, ports
        # a router that takes lasting openings only
        slow, only_lasting = 0.0, True
        calls.clear()
        do("open")
        _, r = do("ready")
        assert r[5] == "1" and ports == {"20000": "0"} and [c[1] for c in calls[:2]] == ["7200", "0"], (r, ports, calls)
        # the game closed without leaving: the port goes too (atexit)
        p.stdin.close()
        assert p.wait(20) == 0 and ports == {}, ports
    print("nat_test: all passed")


main()
