#!/usr/bin/env python3
"""Generate Fura3DXPlus custom arcade disc sprites (Single Player, Local Multi, NPC versus)
and topbar titles matching Super3DX+'s exact vsdiscs.py / extrapack.py style, and patch them
into existing menu_extra.bin WMN3 archives without losing existing sprites or animations."""
import os
import struct
import sys
import zlib
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import headline  # noqa: E402
import vsdiscs  # noqa: E402

SS = vsdiscs.SS
EX_DISC_BASE = 116000
EX_TITLE_BASE = 116100


def draw_picto_single(w, h, car_fn):
    """Single tuned sports car silhouette."""
    im = Image.new("L", (w, h), 255)
    car_fn(ImageDraw.Draw(im), w, h, tuned=True)
    return im


def draw_picto_local(w, h):
    """Crisp 2x2 split-screen display frame icon for Local Multi."""
    im = Image.new("L", (w, h), 255)
    d = ImageDraw.Draw(im)
    lw = int(3.0 * SS)
    mw, mh = w * 0.74, h * 0.72
    x0, y0 = (w - mw) * 0.5, (h - mh) * 0.5
    x1, y1 = x0 + mw, y0 + mh
    d.rounded_rectangle((x0, y0, x1, y1), radius=h * 0.10, outline=0, width=lw)
    mx, my = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    d.line([(mx, y0), (mx, y1)], fill=0, width=lw)
    d.line([(x0, my), (x1, my)], fill=0, width=lw)
    # 4 mini car silhouettes / steering dots in each quadrant
    qw, qh = mw * 0.34, mh * 0.24
    for qx in (x0 + mw * 0.25, x0 + mw * 0.75):
        for qy in (y0 + mh * 0.25, y0 + mh * 0.75):
            d.rounded_rectangle((qx - qw * 0.5, qy - qh * 0.5, qx + qw * 0.5, qy + qh * 0.5),
                                radius=qh * 0.35, fill=0)
    return im


def draw_picto_lab(w, h):
    """Crisp Erlenmeyer lab flask with bubbling liquid and gauge ticks for Experimental Lab."""
    im = Image.new("L", (w, h), 255)
    d = ImageDraw.Draw(im)
    lw = int(3.0 * SS)
    cx = w * 0.50
    top_y = h * 0.14
    neck_y = h * 0.36
    bot_y = h * 0.86
    neck_hw = w * 0.10
    base_hw = w * 0.30
    lip_hw = w * 0.14

    # Flask lip at top
    d.line([(cx - lip_hw, top_y), (cx + lip_hw, top_y)], fill=0, width=int(3.4 * SS))
    # Flask outer silhouette (neck -> flared conical body -> flat base)
    pts = [
        (cx - neck_hw, top_y),
        (cx - neck_hw, neck_y),
        (cx - base_hw, bot_y - h * 0.04),
        (cx - base_hw + w * 0.04, bot_y),
        (cx + base_hw - w * 0.04, bot_y),
        (cx + base_hw, bot_y - h * 0.04),
        (cx + neck_hw, neck_y),
        (cx + neck_hw, top_y),
    ]
    d.line(pts, fill=0, width=lw, joint="curve")

    # Filled dark liquid in lower half of flask
    liq_y = h * 0.60
    t = (liq_y - neck_y) / (bot_y - h * 0.04 - neck_y)
    liq_hw = neck_hw + (base_hw - neck_hw) * t - lw * 0.4
    liq_pts = [
        (cx - liq_hw, liq_y),
        (cx - base_hw + lw * 0.5, bot_y - h * 0.04),
        (cx - base_hw + w * 0.04, bot_y - lw * 0.4),
        (cx + base_hw - w * 0.04, bot_y - lw * 0.4),
        (cx + base_hw - lw * 0.5, bot_y - h * 0.04),
        (cx + liq_hw, liq_y),
    ]
    d.polygon(liq_pts, fill=0)

    # White bubbles inside liquid + black bubble rising in neck
    for bx, by, br, col in (
        (cx - w * 0.07, h * 0.72, h * 0.055, 255),
        (cx + w * 0.08, h * 0.76, h * 0.045, 255),
        (cx + w * 0.02, h * 0.67, h * 0.035, 255),
        (cx - w * 0.02, h * 0.48, h * 0.040, 0),
        (cx + w * 0.05, h * 0.30, h * 0.032, 0),
    ):
        d.ellipse((bx - br, by - br, bx + br, by + br), fill=col)

    # Small speed/physics lightning bolt on right side
    lx = w * 0.78
    bolt = [
        (lx + w * 0.03, h * 0.22),
        (lx - w * 0.05, h * 0.50),
        (lx + w * 0.01, h * 0.50),
        (lx - w * 0.03, h * 0.78),
        (lx + w * 0.06, h * 0.46),
        (lx, h * 0.46),
    ]
    d.polygon(bolt, fill=0)
    return im


def render_disc_two_line(picto_im, line1, line2, font_path):
    """256x256 transparent disc overlay matching vsdiscs.icon() and extrapack.disc()."""
    out = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    x0, y0, x1, y1 = vsdiscs.BOX
    big = Image.new("RGBA", (256 * SS, 256 * SS), (0, 0, 0, 0))
    ImageDraw.Draw(big).rounded_rectangle(
        (x0 * SS, y0 * SS, x1 * SS - 1, y1 * SS - 1),
        radius=6 * SS, fill=(255, 255, 255, 255), outline=(40, 40, 40, 255), width=2 * SS
    )
    out.alpha_composite(big.resize((256, 256), Image.LANCZOS))
    inner = (x0 + 4, y0 + 4, x1 - 4, y1 - 4)
    iw, ih = inner[2] - inner[0], inner[3] - inner[1]
    p = picto_im.resize((iw, ih), Image.LANCZOS)
    black = Image.new("RGBA", (iw, ih), (0, 0, 0, 255))
    out.paste(black, inner[:2], Image.eval(p, lambda v: 255 - v))

    big = Image.new("RGBA", (256 * SS, 256 * SS), (0, 0, 0, 0))
    f = vsdiscs.fit_font(font_path, max(line1, line2, key=len), 30 * SS, 168 * SS)
    vsdiscs.text_edge(big, (128 * SS, 82 * SS), line1, f, width=2 * SS)
    vsdiscs.text_edge(big, (128 * SS, 108 * SS), line2, f, width=2 * SS)
    out.alpha_composite(big.resize((256, 256), Image.LANCZOS))
    return out


def npc_versus(font_path):
    """NPC VERSUS on the versus select, before extrapack.py's VS_DISCS (LAN versus and on) and in the same lettering: its disc and the line under it. The
    line's band is drawn here, not taken from the arcade's, so that both can be built into the program."""
    import extrapack
    line = "Race against up to 11 CPU rivals."
    disc = extrapack.vs_words(Image.new("RGBA", (256, 256)), "NPC\nversus", None, font_path)
    band = Image.new("RGBA", (512, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(band)
    for x in range(86, 448):  # (black, a quarter opaque and more behind the words, fading out on the right)
        a = min(1.0, (448 - x) / 98.0)
        d.line([(x, 2), (x, 61)], fill=(0, 0, 0, round(64 * a)))
        d.line([(x, 16), (x, 47)], fill=(0, 0, 0, round(112 * a)))
    f = min((vsdiscs.fit_font(font_path, text, 18 * SS, vsdiscs.LINE_W * SS) for _, _, text in extrapack.VS_DISCS), key=lambda f: f.size)
    big = Image.new("RGBA", (512 * SS, 64 * SS), (0, 0, 0, 0))
    ImageDraw.Draw(big).text((vsdiscs.LINE_X * SS, 34 * SS), line, font=f, fill=(255, 255, 255, 255), anchor="lm")
    band.alpha_composite(big.resize((512, 64), Image.LANCZOS))
    return disc, band


def patch_menu_extra(path, new_sprites):
    """Replace or append sprites in an existing WMN3 menu_extra.bin, preserving the anim tail."""
    with open(path, "rb") as f:
        magic = f.read(4)
        assert magic == b"WMN3", f"unexpected magic in {path}"
        n, = struct.unpack("<I", f.read(4))
        existing = []
        for _ in range(n):
            sid, w, h, z = struct.unpack("<iHHI", f.read(12))
            data = f.read(z if z else w * h * 4)
            existing.append((sid, w, h, z, data))
        tail = f.read()

    new_ids = {sid for sid, _ in new_sprites}
    kept = [row for row in existing if row[0] not in new_ids]
    for sid, im in new_sprites:
        px = im.convert("RGBA").tobytes()
        z = zlib.compress(px, 9)
        kept.append((sid, im.width, im.height, len(z), z))

    with open(path, "wb") as f:
        f.write(b"WMN3" + struct.pack("<I", len(kept)))
        for sid, w, h, z, data in kept:
            f.write(struct.pack("<iHHI", sid, w, h, z) + data)
        f.write(tail)
    print(f"patched {path}: {len(kept)} sprites (+{len(new_sprites)} custom)")


def build_fura_sprites(font=None, car_fn=None, pause_word_fn=None, ex_disc_base=EX_DISC_BASE, ex_title_base=EX_TITLE_BASE):
    """Build all Fura3DXPlus custom discs, topbar titles, NPC band, and NEW RACE pause word."""
    if font is None:
        font = vsdiscs.default_font()
    if car_fn is None or pause_word_fn is None:
        import extrapack
        if car_fn is None:
            car_fn = extrapack.car
        if pause_word_fn is None:
            pause_word_fn = extrapack.pause_word
    iw, ih = (vsdiscs.BOX[2] - vsdiscs.BOX[0] - 8) * SS, (vsdiscs.BOX[3] - vsdiscs.BOX[1] - 8) * SS

    im_single = render_disc_two_line(draw_picto_single(iw, ih, car_fn), "Single", "Player", font)
    im_local = render_disc_two_line(draw_picto_local(iw, ih), "Local", "Multi", font)
    im_lab = render_disc_two_line(draw_picto_lab(iw, ih), "Experimental", "Lab", font)
    im_npc, im_npc_txt = npc_versus(font)
    im_new_race = pause_word_fn("NEW RACE", font)

    return [
        (ex_disc_base + 19, im_single),
        (ex_disc_base + 20, im_local),
        (ex_disc_base + 23, im_lab),
        (ex_disc_base + 43, im_npc),
        (ex_disc_base + 53, im_npc_txt),
        (ex_title_base + 35, headline.render_title_sprite("Select play mode")),
        (ex_title_base + 36, headline.render_title_sprite("Local multiplayer")),
        (ex_title_base + 37, headline.render_title_sprite("NPC versus battle")),
        (ex_title_base + 38, headline.render_title_sprite("Experimental Lab")),
        (123014, im_new_race),
    ]


def write_c_header(path, font=None):
    """Generate a tracked, 100%-original MIT-licensed C header embedding Fura3DXPlus's
    custom arcade disc sprites, glowing topbar titles, and NEW RACE pause word so every
    build displays them even when an older/unmodified menu_extra.bin is used."""
    if font is None:
        font = vsdiscs.default_font()
    import extrapack
    iw, ih = (vsdiscs.BOX[2] - vsdiscs.BOX[0] - 8) * SS, (vsdiscs.BOX[3] - vsdiscs.BOX[1] - 8) * SS
    # Only embed 100% original PIL-generated assets (zero arcade-derived files):
    # - 116030 Single Player, 116031 Local Multi, 116033 Experimental Lab, 116043 and 116053 NPC versus and its line
    # - 116160..116163 glowing red topbar titles (SIL OFL Libre Franklin)
    # - 123014 NEW RACE pause word
    npc_disc, npc_txt = npc_versus(font)
    items = [
        (EX_DISC_BASE + 30, render_disc_two_line(draw_picto_single(iw, ih, extrapack.car), "Single", "Player", font)),
        (EX_DISC_BASE + 31, render_disc_two_line(draw_picto_local(iw, ih), "Local", "Multi", font)),
        (EX_DISC_BASE + 33, render_disc_two_line(draw_picto_lab(iw, ih), "Experimental", "Lab", font)),
        (EX_DISC_BASE + 43, npc_disc),
        (EX_DISC_BASE + 53, npc_txt),
        (EX_TITLE_BASE + 60, headline.render_title_sprite("Select play mode")),
        (EX_TITLE_BASE + 61, headline.render_title_sprite("Local multiplayer")),
        (EX_TITLE_BASE + 62, headline.render_title_sprite("NPC versus battle")),
        (EX_TITLE_BASE + 63, headline.render_title_sprite("Experimental Lab")),
        (123014, extrapack.pause_word("NEW RACE", font)),
    ]
    lines = [
        "/* Auto-generated by tools/pack_fura_discs.py --gen-header (100% original PIL artwork, MIT licensed).",
        " * Embedded fallback for Fura3DXPlus custom discs & headlines so every build shows full custom",
        " * artwork even when paired with an older or unmodified data/menu_extra.bin. */",
        "#ifndef FURA_DISCS_BIN_H",
        "#define FURA_DISCS_BIN_H",
        "#include <stdint.h>",
        "",
        "typedef struct {",
        "  int id;",
        "  uint16_t w, h;",
        "  uint32_t zsize;",
        "  const uint8_t *zdata;",
        "} fura_emb_sprite;",
        "",
    ]
    meta = []
    tot = 0
    for sid, im in items:
        z = zlib.compress(im.convert("RGBA").tobytes(), 9)
        tot += len(z)
        arr = f"FURA_EMB_{sid}"
        lines.append(f"static const uint8_t {arr}[{len(z)}] = {{")
        for i in range(0, len(z), 20):
            chunk = ",".join(str(b) for b in z[i:i + 20])
            lines.append(f"  {chunk},")
        lines.append("};")
        meta.append((sid, im.width, im.height, len(z), arr))
    lines.append("")
    lines.append(f"static const fura_emb_sprite FURA_EMB_SPRITES[{len(meta)}] = {{")
    for sid, w, h, zlen, arr in meta:
        lines.append(f"  {{ {sid}, {w}, {h}, {zlen}u, {arr} }},")
    lines.append("};")
    lines.append("#define FURA_EMB_SPRITE_COUNT ((int)(sizeof FURA_EMB_SPRITES / sizeof FURA_EMB_SPRITES[0]))")
    lines.append("#endif /* FURA_DISCS_BIN_H */")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print(f"wrote {path}: {len(meta)} original sprites ({tot} bytes compressed)")


def main():
    if len(sys.argv) >= 3 and sys.argv[1] == "--gen-header":
        write_c_header(sys.argv[2])
        return

    sprites = build_fura_sprites()

    for rel in (
        "output/data/menu_extra.bin",
        "Fura3DXPlus-Export/data/menu_extra.bin",
        "Fura3DXPlus-Japan/data/menu_extra.bin",
        "Super3DXPlus-Export/data/menu_extra.bin",
        "Super3DXPlus-Japan/data/menu_extra.bin",
        "data/menu_extra.bin",
        "output-switch/switch/Fura3DXPlus/data/menu_extra.bin",
    ):
        if os.path.isfile(rel):
            patch_menu_extra(rel, sprites)


if __name__ == "__main__":
    main()
