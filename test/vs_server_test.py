"""tools/vs_server.py: a racer who timed out and came back is relayed again, and a loaded one (status 70) is not dropped after 6 s.

    python3 test/vs_server_test.py"""
import os, socket, struct, subprocess, sys, time

M = b"WV\x01"
HELLO, LOBBY, START, GO, RACE = 1, 2, 3, 4, 5
SERVER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools", "vs_server.py")


def client():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 0))
    s.settimeout(0.3)
    return s


def drain(s):
    out = []
    try:
        while True:
            out.append(s.recv(4096))
    except socket.timeout:
        return out


def main():
    probe = client()
    at = ("127.0.0.1", probe.getsockname()[1])
    probe.close()
    srv = subprocess.Popen([sys.executable, SERVER, str(at[1])], stdout=subprocess.DEVNULL)
    try:
        time.sleep(0.7)
        a, b = client(), client()
        hello = lambda s, i, st: s.sendto(M + bytes([HELLO]) + struct.pack("<IB16sB", i, st, b"P", 0), at)
        hello(a, 1, 0), time.sleep(0.1), hello(b, 2, 0), time.sleep(0.1)
        a.sendto(M + bytes([START, 0, 5]), at)
        go = [p for p in drain(b) if p[3] == GO]
        assert go, "no GO"
        race = lambda pcb: M + bytes([RACE]) + go[0][4:8] + bytes([pcb]) + bytes(0x278)
        a.sendto(race(0), at)
        assert race(0) in drain(b), "not relayed"

        b.sendto(race(1), at)  # (racing: silent for 5 s is gone)
        for _ in range(12):
            hello(a, 1, 1), time.sleep(0.5)
        drain(a), drain(b)
        hello(b, 2, 1), time.sleep(0.1), drain(b)
        b.sendto(race(1), at), a.sendto(race(0), at)
        assert race(1) in drain(a), "the returned player's packets are not relayed"
        assert race(0) in drain(b), "the returned player gets no packets"

        hello(b, 2, 70)  # (loaded, then a stall of 7 s)
        for _ in range(14):
            hello(a, 1, 1), time.sleep(0.5)
        last = [p for p in drain(a) if p[3] == LOBBY][-1]
        assert last[4] == 2, "a loaded player was dropped"
        print("ALL OK")
    finally:
        srv.terminate()
        srv.wait(5)


if __name__ == "__main__":
    main()
