#!/usr/bin/env python3
"""icon.py W H OUT [LABEL]: the console's icon: the user's own (output/switch/custom_icon.jpg), else the tracked one, on its own background colour; LABEL: the edition's ribbon"""
import os, sys
from PIL import Image
E = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); R = os.path.dirname(E)
sys.path.insert(0, os.path.join(R, "tools"))
from edition_ribbon import ribbon
w, h, out = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
src = next(p for p in (os.path.join(R, "output/switch/custom_icon.jpg"), os.path.join(R, "platform/switch/icon.jpg")) if os.path.exists(p))
a = Image.open(src).convert("RGB")
o = Image.new("RGB", (w, h), a.getpixel((1, 1)))
o.paste(a.resize((h, h), Image.LANCZOS), ((w - h) // 2, 0))
if len(sys.argv) > 4: o.paste(ribbon(o.crop((w - h, 0, w, h)), sys.argv[4]).convert("RGB"), (w - h, 0))
o.convert("RGB").save(out)
