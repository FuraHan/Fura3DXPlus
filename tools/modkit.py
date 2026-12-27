"""The game folder's mods/ (build.py package and setup): the folders mods are put in, each with its README.txt and template.

    python tools/modkit.py <game folder> [<data folder>]
    python tools/modkit.py samples <folder> [<car>]        (.f3mod files to try EXTRAS > MODS with, docs/features/MODS.md)

mods/nameplate/: a picture there takes the race's name plate's place (src/hud.c). template.png is an outline of the plate's
shape and of where the game draws on it (class, title, name, speed, power), on a transparent background, six times the plate's size; the
plate's own picture is not in it. The game skips any file whose name starts with "template". Files the player put there are never touched.

samples: a livery (for the car's id, the Supra's by default), a name plate with its parts moved and a music pack, and in bad/ files the game must
refuse with a message and nothing left behind. The script draws and plays all of it itself: none of the arcade's. It needs ffmpeg (FFMPEG, or
the PATH) for the songs.
"""
import io
import json
import math
import os
import struct
import sys
import zipfile

SCALE = 6
PLATE = (204, 64)  # cons_p_speed_waku
# what src/hud.c draw_plate puts on the plate, in the plate's pixels: (label, x0, y0, x1, y1)
AREAS = [
    ("CLASS", 20, 3, 68, 19),
    ("TITLE", 71, 3, 184, 19),
    ("SPEED", 7, 24, 85, 60),
    ("km/h", 72, 40, 108, 56),
    ("NAME", 71, 22, 167, 40),
    ("POWER / GRADE", 110, 40, 186, 56),
]

README = """NAMEPLATE MOD
=============

Replace the name plate shown at the bottom right of the screen during races
(the one with your class, title, name, speed and horsepower) with your own picture.

How to:
1. Make a picture 1224 x 384 pixels (any size works, but it is stretched to that shape).
   PNG keeps transparency; JPG works too.
2. Use template.png in this folder as a guide: it shows the plate's outline and where
   the game draws the class, title, name, speed and power on top of your picture.
   Draw on a new layer and leave the template out of the final picture.
3. Save it in this folder with any name that does not start with "template",
   for example my_plate.png.
4. Start the game. Your picture is used in every race.

If there are several pictures here, the first by name is used, or the one chosen in
the game: EXTRAS > MODS > NAME PLATES. There you can also move the parts.
To go back to the normal plate, move your picture out of this folder.
log.txt (in the save folder) says which picture was loaded, or why one was not.
"""


def plate_mask(data_dir):
    """the plate's opacity (204 x 64, 0..255) from data/hud.bin, or None"""
    path = os.path.join(data_dir, "hud.bin") if data_dir else ""
    if not path or not os.path.isfile(path):
        return None
    with open(path, "rb") as f:
        if f.read(4) != b"WHD1":
            return None
        n = struct.unpack("<I", f.read(4))[0]
        for _ in range(n):
            name = f.read(32).split(b"\0")[0]
            w, h = struct.unpack("<2I", f.read(8))
            px = f.read(w * h * 4)
            if name == b"cons_p_speed_waku" and len(px) == w * h * 4:
                return w, h, px[3::4]
    return None


def nameplate_template(out, data_dir=None):
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
    W, H = PLATE[0] * SCALE, PLATE[1] * SCALE
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    m = plate_mask(data_dir)
    if m:  # the plate's edge alone: where its opacity crosses half, a line (none of its picture)
        mw, mh, alpha = m
        mask = Image.frombytes("L", (mw, mh), bytes(alpha)).resize((W, H), Image.BILINEAR).point(lambda a: 255 if a >= 128 else 0)
        line = mask.filter(ImageFilter.MaxFilter(5))  # (grown by 2, less the shrunk: a ring 4 pixels wide on the edge)
        line.paste(0, mask=mask.filter(ImageFilter.MinFilter(5)))
        img.paste((255, 255, 255, 255), mask=line)
    else:
        ImageDraw.Draw(img).rectangle([1, 1, W - 2, H - 2], outline=(255, 255, 255, 255), width=3)
    d = ImageDraw.Draw(img)
    try:
        font = ImageFont.truetype("arial.ttf", 18)
    except Exception:
        font = ImageFont.load_default()
    for label, x0, y0, x1, y1 in AREAS:
        r = [x0 * SCALE, y0 * SCALE, x1 * SCALE - 1, y1 * SCALE - 1]
        for i in range(r[0], r[2], 12):  # dashed edges
            d.line([i, r[1], min(i + 6, r[2]), r[1]], fill=(0, 220, 255, 255), width=2)
            d.line([i, r[3], min(i + 6, r[2]), r[3]], fill=(0, 220, 255, 255), width=2)
        for j in range(r[1], r[3], 12):
            d.line([r[0], j, r[0], min(j + 6, r[3])], fill=(0, 220, 255, 255), width=2)
            d.line([r[2], j, r[2], min(j + 6, r[3])], fill=(0, 220, 255, 255), width=2)
        d.text((r[0] + 6, r[1] + 4), label, fill=(255, 230, 0, 255), font=font)
    img.save(out)


def make_mods(game_dir, data_dir=None):
    """mods/nameplate/ with README.txt and template.png (made again; the player's own files stay)"""
    np_dir = os.path.join(game_dir, "mods", "nameplate")
    os.makedirs(np_dir, exist_ok=True)
    open(os.path.join(np_dir, "README.txt"), "w", newline="\r\n" if os.name == "nt" else "\n").write(README)
    nameplate_template(os.path.join(np_dir, "template.png"), data_dir)
    return np_dir


def png(img):
    b = io.BytesIO()
    img.save(b, "PNG")
    return b.getvalue()


def sample_page(size=2048):
    """a livery's picture: stripes and a number in every square, see-through between them"""
    from PIL import Image, ImageDraw, ImageFont
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    for k in range(-size, size, 512):
        d.polygon([(k, size), (k + size, 0), (k + size + 128, 0), (k + 128, size)], fill=(230, 40, 60, 255))
        d.polygon([(k + 160, size), (k + size + 160, 0), (k + size + 192, 0), (k + 192, size)], fill=(255, 255, 255, 255))
    font = ImageFont.load_default(56)
    for y in range(8):
        for x in range(8):
            d.text((x * 256 + 128, y * 256 + 128), str(y * 8 + x + 1), fill=(20, 60, 160, 255), font=font, anchor="mm")
    return img


def sample_plate():
    from PIL import Image, ImageDraw
    W, H = PLATE[0] * SCALE, PLATE[1] * SCALE
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([12, 12, W - 13, H - 13], 60, fill=(16, 24, 48, 225), outline=(0, 220, 255, 255), width=8)
    d.polygon([(W * 0.52, H - 20), (W * 0.62, 20), (W * 0.65, 20), (W * 0.55, H - 20)], fill=(0, 220, 255, 90))
    return img


def sample_song(notes, seconds=16, rate=22050):
    """a few notes over and over, as an .ogg (the only kind a pack holds)"""
    import shutil
    import subprocess
    import wave
    b = io.BytesIO()
    with wave.open(b, "wb") as w:
        w.setnchannels(1), w.setsampwidth(2), w.setframerate(rate)
        step = rate // 4
        w.writeframes(b"".join(struct.pack("<h", int(9000 * math.exp(-4.0 * (i % step) / step) * math.sin(2 * math.pi * notes[i // step % len(notes)] * i / rate))) for i in range(seconds * rate)))
    return subprocess.run([os.environ.get("FFMPEG") or shutil.which("ffmpeg") or "ffmpeg", "-v", "error", "-i", "-", "-c:a", "libvorbis", "-f", "ogg", "-"], input=b.getvalue(), stdout=subprocess.PIPE, check=True).stdout


def samples(out, car="toy_JZA80"):
    def pack(name, manifest, files=()):
        os.makedirs(os.path.dirname(os.path.join(out, name)), exist_ok=True)
        with zipfile.ZipFile(os.path.join(out, name), "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("manifest.json", json.dumps({"s3mod": 1, "maker": "modkit.py", "description": "A sample to try the mods with", **manifest}, indent=1))
            for n, b in files:
                z.writestr(n, b)

    page, plate = png(sample_page()), png(sample_plate())
    pack("sample_livery.f3mod", {"type": "livery", "name": "Sample livery", "car": car, "layers": ["PAGE pic_1.png 0 0 1 0 0 1"]}, [("page.png", page), ("pic_1.png", page)])
    parts = ["SPEED 92 0 1 1", "KMH 86 0 1 1", "NAME -58 2 1 1", "POWER -98 0 1 1"]
    pack("sample_plate.f3mod", {"type": "nameplate", "name": "Sample plate", "picture": "plate.png", "parts": parts}, [("plate.png", plate)])
    pack("sample_music.f3mod", {"type": "music", "name": "サンプル Sample music", "cover": "cover.png", "songs": ["up.ogg", "down.ogg"], "titles": ["上へ Up and up", "down_again"]},
         [("cover.png", png(sample_page(512))), ("up.ogg", sample_song([220, 277, 330, 440])), ("down.ogg", sample_song([392, 330, 262, 196]))])

    good = open(os.path.join(out, "sample_plate.f3mod"), "rb").read()
    os.makedirs(os.path.join(out, "bad"), exist_ok=True)
    for name, b in (("cut_off", good[:len(good) // 2]), ("one_byte_changed", good[:1000] + bytes([good[1000] ^ 1]) + good[1001:]), ("not_a_mod", plate)):
        with open(os.path.join(out, "bad", name + ".f3mod"), "wb") as f:
            f.write(b)
    pack("bad/leaves_its_folder.f3mod", {"type": "nameplate", "name": "Outside", "picture": "plate.png"}, [("plate.png", plate), ("../../outside.txt", b"no")])
    pack("bad/no_picture.f3mod", {"type": "nameplate", "name": "No picture", "picture": "plate.png"})
    pack("bad/newer_game.f3mod", {"s3mod": 2, "type": "nameplate", "name": "Newer", "picture": "plate.png"}, [("plate.png", plate)])
    pack("bad/song_not_ogg.f3mod", {"type": "music", "name": "Not an ogg", "songs": ["song.mp3"]}, [("song.mp3", b"ID3" + bytes(500))])
    pack("bad/unknown_type.f3mod", {"type": "engine", "name": "Engine"})
    pack("bad/unknown_car.f3mod", {"type": "livery", "name": "No such car", "car": "no_CAR"}, [("page.png", page)])
    pack("bad/wrong_seal.f3mod", {"type": "livery", "name": "Not its maker's", "car": car, "locked": 1, "seal": "0" * 64}, [("page.bin", bytes(16) + page)])
    return out


if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1:] == ["samples"]:
        sys.exit(__doc__)
    if sys.argv[1] == "samples":
        print("made", samples(*sys.argv[2:4]))
        sys.exit()
    print("made", make_mods(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else os.path.join(sys.argv[1], "data")))
