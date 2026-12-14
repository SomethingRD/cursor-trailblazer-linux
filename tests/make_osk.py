#!/usr/bin/env python3
"""Builds small .osk files (zip archives) for testing the skin import."""
import sys, zipfile, io, math, struct, zlib
from PIL import Image, ImageDraw

def ring(size, color):
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    c = size / 2
    d.ellipse([c - size * .45, c - size * .45, c + size * .45, c + size * .45], outline=color, width=max(2, size // 12))
    d.ellipse([c - size * .12, c - size * .12, c + size * .12, c + size * .12], fill=color)
    return im

def glow(size, color):
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    px = im.load()
    c = size / 2
    for y in range(size):
        for x in range(size):
            d = math.hypot(x + .5 - c, y + .5 - c) / c
            if d < 1:
                px[x, y] = (*color, int(255 * (1 - d) ** 1.5))
    return im

def png_bytes(im):
    b = io.BytesIO(); im.save(b, "PNG"); return b.getvalue()

def build(path, folder="", cursor=True, trail=True, x2=True):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        if cursor:
            z.writestr(folder + ("cursor@2x.png" if x2 else "cursor.png"), png_bytes(ring(128 if x2 else 64, (255, 120, 60))))
        if trail:
            z.writestr(folder + "cursortrail.png", png_bytes(glow(48, (255, 90, 160))))
        z.writestr(folder + "skin.ini", "[General]\nName: Test\n")

if __name__ == "__main__":
    out = sys.argv[1]
    build(out + "/full.osk")
    build(out + "/nested.osk", folder="My Skin/")
    build(out + "/cursor_only.osk", trail=False)
    build(out + "/trail_only.osk", cursor=False)
    build(out + "/plain.osk", x2=False)
    with zipfile.ZipFile(out + "/empty.osk", "w") as z: z.writestr("skin.ini", "x")
    open(out + "/garbage.osk", "wb").write(b"not a zip at all" * 10)
    # a zip whose "png" is not a png
    with zipfile.ZipFile(out + "/badpng.osk", "w", zipfile.ZIP_DEFLATED) as z: z.writestr("cursor.png", b"hello" * 20)
    # a decompression bomb: claims a small image but inflates huge
    with zipfile.ZipFile(out + "/bomb.osk", "w", zipfile.ZIP_DEFLATED) as z: z.writestr("cursor.png", b"\0" * (40 << 20))
    print("built")
