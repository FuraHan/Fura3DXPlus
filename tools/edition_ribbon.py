#!/usr/bin/env python3
"""The edition's corner ribbon (LITE, MINI) across an app icon's top right, over the default art or a custom logo alike.

    python3 tools/edition_ribbon.py in.png out.png LITE"""
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFont

FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fonts", "DejaVuSans-Bold.ttf")
ORANGE, DARK = (255, 107, 13, 255), (24, 14, 8, 255)  # (ui_design_tokens.json accent_orange_bar)
SS = 4  # supersampling, for clean slanted edges


def ribbon(im, text):
    """a square picture with a diagonal band reading text across its top right corner (RGBA)"""
    im = im.convert("RGBA")
    s = im.width * SS
    band = round(s * 0.19)
    strip = Image.new("RGBA", (s * 2, band), DARK)  # (longer than the corner: the icon's edges cut it)
    d = ImageDraw.Draw(strip)
    edge, line = max(1, band // 16), max(1, band // 24)
    d.rectangle((0, edge, strip.width, band - 1 - edge), fill=ORANGE)
    for y in (edge * 2 + line, band - 1 - edge * 2 - line):  # (the stitching of a printed ribbon)
        d.line((0, y, strip.width, y), fill=(255, 255, 255, 170), width=line)
    font = ImageFont.truetype(FONT, round(band * 0.56))
    d.text((s, band / 2), text, font=font, anchor="mm", fill=(255, 255, 255, 255), stroke_width=max(1, band // 22), stroke_fill=DARK)
    strip = strip.rotate(-45, Image.BICUBIC, expand=True)
    layer = Image.new("RGBA", (s, s))
    c = round(s * 0.22)  # (the band's middle: this far in from the corner, along both edges)
    layer.alpha_composite(strip.crop((strip.width // 2 - (s - c), strip.height // 2 - c,
                                      strip.width // 2 + c, strip.height // 2 + (s - c))))
    layer = layer.resize(im.size, Image.LANCZOS)
    # (on a shaped icon, rounded or cut out, the ribbon keeps to the shape)
    a = layer.getchannel("A")
    layer.putalpha(ImageChops.multiply(a, im.getchannel("A")))
    im.alpha_composite(layer)
    return im


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    pic = Image.open(sys.argv[1]).convert("RGBA")
    side = min(pic.size)
    pic = pic.crop(((pic.width - side) // 2, (pic.height - side) // 2, (pic.width + side) // 2, (pic.height + side) // 2))
    out = ribbon(pic, sys.argv[3])
    out.save(sys.argv[2]) if sys.argv[2].lower().endswith(".png") else out.convert("RGB").save(sys.argv[2], quality=92)
