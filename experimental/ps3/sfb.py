#!/usr/bin/env python3
"""sfb.py TITLEID OUT: PS3_DISC.SFB, the file in a disc's root that says it is a PS3 game: a table (name, offset, length) and the two values it points to"""
import struct
import sys

tid, out = sys.argv[1:]
row = lambda name, at, n: name.encode().ljust(16, b"\0") + struct.pack(">II8x", at, n)
b = b".SFB" + struct.pack(">I", 0x10000) + bytes(24) + row("HYBRID_FLAG", 0x200, 0x20) + row("TITLE_ID", 0x220, 0x10)
b = b.ljust(0x200, b"\0") + b"g".ljust(0x20, b"\0") + (tid[:4] + "-" + tid[4:]).encode().ljust(0x10, b"\0")
open(out, "wb").write(b.ljust(0x600, b"\0"))
