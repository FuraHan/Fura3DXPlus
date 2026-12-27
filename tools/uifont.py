#!/usr/bin/env python3
"""Makes src/uifont.h: the letters of the MODS screens' titles (src/hud.c hud_ui_label) as one grey picture.

The other menus' titles are ready-made pictures (tools/headline); these have the player's own names in them, so they need the letters themselves:
Libre Franklin's, as those pictures (tools/headline/fonts, SIL Open Font License). The picture is kept in the source, as nothing of it comes from the
arcade's data. Run it again only to change it:  python3 tools/uifont.py   (needs Pillow)
"""
import io
import os

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = os.path.join(HERE, "headline", "fonts", "LibreFranklin[wght].ttf")
OUT = os.path.join(HERE, "..", "src", "uifont.h")
EM = 54            # a letter's size in the picture
PAD = 4            # empty pixels round each, for the smaller copies GL makes
WIDTH = 512
WEIGHT = 720


def main():
    cells, letters, kern = [], [], []
    font = ImageFont.truetype(FONT, EM)
    font.set_variation_by_axes([WEIGHT])
    for c in range(32, 127):
        box = font.getbbox(chr(c), anchor="ls")
        img = Image.new("L", (max(box[2] - box[0], 1), max(box[3] - box[1], 1)))
        ImageDraw.Draw(img).text((-box[0], -box[1]), chr(c), font=font, fill=255, anchor="ls")
        cells.append(img.point(lambda v: round(v / 17) * 17))  # (sixteen greys are enough for an edge, and half the size)
        letters.append((box[0], box[1], font.getlength(chr(c))))
    big = ImageFont.truetype(FONT, 1000)
    big.set_variation_by_axes([WEIGHT])
    one = [big.getlength(chr(c)) for c in range(32, 127)]
    for a in range(33, 127):
        for b in range(33, 127):
            off = big.getlength(chr(a) + chr(b)) - one[a - 32] - one[b - 32]
            if abs(off) >= 12 and chr(a).isalnum():
                kern.append((a, b, round(off / 4)))

    x = y = row = 0
    at = {}
    for i in sorted(range(len(cells)), key=lambda i: -cells[i].height):
        w, h = cells[i].size
        if x + w + 2 * PAD > WIDTH:
            x, y, row = 0, y + row, 0
        at[i] = (x + PAD, y + PAD, w, h)
        x, row = x + w + 2 * PAD, max(row, h + 2 * PAD)
    height = 1
    while height < y + row:
        height *= 2
    page = Image.new("L", (WIDTH, height))
    for i, box in at.items():
        page.paste(cells[i], box[:2])
    raw = io.BytesIO()
    page.save(raw, "PNG", optimize=True)
    data = raw.getvalue()

    with open(OUT, "w", newline="\n") as f:
        f.write("/* Made by tools/uifont.py: the letters of the MODS screens' titles (Libre Franklin, SIL Open Font License: tools/headline/fonts/OFL-librefranklin.txt) */\n")
        f.write(f"#define UIF_EM {EM}.0f\n#define UIF_W {WIDTH}.0f\n#define UIF_H {height}.0f\n")
        f.write(f"#define UIF_CAP {-letters[ord('H') - 32][1]}.0f /* a capital's height */\n")
        f.write("/* x, y, w, h in the picture; from the pen to its left, and to its top; the step to the next (1/64) */\n")
        f.write("static const short UIF_LETTER[95][7] = {\n")
        for k in range(0, 95, 8):
            f.write("  " + ", ".join("{ %d, %d, %d, %d, %d, %d, %d }" % (at[c] + (letters[c][0], letters[c][1], round(letters[c][2] * 64))) for c in range(k, min(k + 8, 95))) + ",\n")
        f.write("};\n/* pairs that stand closer or wider: the two letters, and 1/250 of the size */\n")
        f.write(f"static const short UIF_KERN[{len(kern)}][3] = {{\n")
        for k in range(0, len(kern), 14):
            f.write("  " + ", ".join("{ %d, %d, %d }" % t for t in kern[k:k + 14]) + ",\n")
        f.write(f"}};\nstatic const unsigned char UIF_PNG[{len(data)}] = {{\n")
        for k in range(0, len(data), 40):
            f.write("  " + ",".join(str(b) for b in data[k:k + 40]) + ",\n")
        f.write("};\n")
    print(f"{WIDTH} x {height}, {len(data)} bytes, {len(kern)} pairs")


main()
