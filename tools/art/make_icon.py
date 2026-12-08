"""Draws the Pioneer Strategy Game icon and writes it for every system.

    python -I tools/art/make_icon.py [--drawer-base PATH/def_drawer.info]

Run it from the project folder; it needs Pillow.

The icon: a gold-edged hexagon of sea holding a green island, with a red
settlement (player 1's colour) and a flag. It is drawn large and scaled down,
with the shapes kept bold so it still reads at 16 pixels.

Writes:
  assets/icon.qoi                          128x128, the window icon (all systems)
  packaging/windows/icon.ico               16-256 px, built into the .exe
  packaging/linux/pioneer-strategy-game.png 256x256, for the .desktop file
  packaging/amigaos4/PioneerStrategyGame.info         the program icon (the hex)
  packaging/amigaos4/drawer/PioneerStrategyGame.info  the drawer icon: AmigaOS's
      plain drawer with the hex on top. It is only rebuilt with --drawer-base,
      pointing at a copy of the system's ENVARC:Sys/def_drawer.info (that file
      belongs to AmigaOS and is not part of this repository).
  The 64x64 pictures (normal and selected) go into the icon files' ARGB
  chunks; the rest of each file is kept.
"""
import argparse
import math
import os
import struct
import sys
import zlib

from PIL import Image, ImageChops, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_art import qoi_encode  # noqa: E402

BIG = 1024
GOLD = (240, 200, 110, 255)
GOLD_DARK = (150, 110, 40, 255)
OUTLINE = (40, 28, 18, 255)
RED = (214, 52, 40, 255)


def hexagon(cx, cy, r):
    return [(cx + r * math.cos(math.radians(60 * k - 90)), cy + r * math.sin(math.radians(60 * k - 90)))
            for k in range(6)]


def vertical_gradient(size, top, bottom):
    g = Image.new("RGBA", (1, size))
    for y in range(size):
        t = y / (size - 1)
        g.putpixel((0, y), tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(4)))
    return g.resize((size, size))


def draw_icon(simple=False):
    """The icon at BIG x BIG. simple: fewer details, for the smallest sizes."""
    S = BIG
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    cx, cy, r = S / 2, S / 2, S * 0.49

    # Shadow, then the outline, gold rim and sea.
    shadow = Image.new("L", (S, S), 0)
    ImageDraw.Draw(shadow).polygon(hexagon(cx + S * 0.012, cy + S * 0.02, r * 0.98), fill=120)
    shadow = shadow.filter(ImageFilter.GaussianBlur(S * 0.012))
    img.paste((0, 0, 0, 255), (0, 0), shadow)
    d = ImageDraw.Draw(img)
    d.polygon(hexagon(cx, cy, r), fill=OUTLINE)
    d.polygon(hexagon(cx, cy, r * 0.955), fill=GOLD)
    d.polygon(hexagon(cx, cy, r * 0.86), fill=GOLD_DARK)
    sea_mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(sea_mask).polygon(hexagon(cx, cy, r * 0.835), fill=255)
    sea = vertical_gradient(S, (70, 150, 210, 255), (20, 70, 140, 255))
    img.paste(sea, (0, 0), sea_mask)

    # Waves.
    if not simple:
        for k, (wx, wy) in enumerate([(0.24, 0.33), (0.70, 0.30), (0.20, 0.70), (0.76, 0.72), (0.50, 0.86)]):
            x, y, w = S * wx, S * wy, S * 0.07
            d.arc([x - w, y - w * 0.5, x, y + w * 0.5], 200, 340, fill=(190, 225, 245, 200), width=int(S * 0.012))
            d.arc([x, y - w * 0.5, x + w, y + w * 0.5], 200, 340, fill=(190, 225, 245, 200), width=int(S * 0.012))

    # The island: sand, then grass, as blobs.
    def blob(scale, fill):
        pts = []
        for k in range(48):
            a = 2 * math.pi * k / 48
            rr = scale * (1 + 0.08 * math.sin(3 * a + 0.6) + 0.05 * math.sin(5 * a + 2.1))
            pts.append((cx + rr * 1.12 * math.cos(a), cy + S * 0.08 + rr * 0.78 * math.sin(a)))
        d.polygon(pts, fill=fill)

    blob(S * 0.30, (236, 214, 150, 255))
    blob(S * 0.26, (96, 170, 72, 255))
    blob(S * 0.20, (120, 190, 84, 255))

    # A road from the settlement to the left.
    if not simple:
        d.line([(cx - S * 0.25, cy + S * 0.16), (cx - S * 0.06, cy + S * 0.12)], fill=OUTLINE, width=int(S * 0.05))
        d.line([(cx - S * 0.25, cy + S * 0.16), (cx - S * 0.06, cy + S * 0.12)], fill=RED, width=int(S * 0.03))

    # The settlement: a house with a pointed roof, outlined.
    hx, hy, hw = cx + S * 0.02, cy + S * 0.10, S * (0.17 if not simple else 0.21)
    house = [(hx - hw, hy + hw * 0.55), (hx - hw, hy - hw * 0.25), (hx, hy - hw), (hx + hw, hy - hw * 0.25),
             (hx + hw, hy + hw * 0.55)]
    d.polygon(house, fill=OUTLINE)
    inner = [(x + (hx - x) * 0.16, y + (hy - y) * 0.16) for x, y in house]
    d.polygon(inner, fill=RED)
    # Roof shading and a door.
    d.polygon([inner[1], inner[2], inner[3], (hx, hy - hw * 0.45)], fill=(170, 36, 28, 255))
    if not simple:
        d.rectangle([hx - hw * 0.18, hy + hw * 0.08, hx + hw * 0.18, hy + hw * 0.47], fill=OUTLINE)

    # The flag: a pole on the hill behind, with a gold pennant.
    fx, fy = cx + S * 0.20, cy - S * 0.20
    pw = int(S * (0.022 if not simple else 0.035))
    d.line([(fx, fy), (fx, cy + S * 0.06)], fill=OUTLINE, width=pw)
    d.polygon([(fx + pw / 2, fy), (fx + S * 0.15, fy + S * 0.05), (fx + pw / 2, fy + S * 0.10)], fill=OUTLINE)
    d.polygon([(fx + pw, fy + S * 0.015), (fx + S * 0.125, fy + S * 0.05), (fx + pw, fy + S * 0.085)], fill=GOLD)
    return img


def scaled(size):
    img = draw_icon(simple=size <= 24)
    return img.resize((size, size), Image.LANCZOS)


def selected_version(img):
    """AmigaOS's selected image: a little brighter, with a gold glow."""
    bright = Image.eval(img.convert("RGBA"), lambda v: min(255, int(v * 1.15)))
    bright.putalpha(img.getchannel("A"))
    alpha = img.getchannel("A").filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(1.5))
    glow = Image.new("RGBA", img.size, (255, 210, 80, 0))
    glow.putalpha(alpha)
    glow.alpha_composite(bright)
    return glow


def argb_chunk(img):
    """An AmigaOS 4 icon ARGB chunk: a 10-byte header, then zlib-packed ARGB."""
    r, g, b, a = img.convert("RGBA").split()
    raw = Image.merge("RGBA", (a, r, g, b)).tobytes()  # bytes in A, R, G, B order
    packed = zlib.compress(raw, 9)
    body = struct.pack(">IIH", 1, len(packed) - 1, 0) + packed
    return b"ARGB" + struct.pack(">I", len(body)) + body + (b"\0" if len(body) & 1 else b"")


def read_amiga_images(path):
    """The ARGB images (normal, selected) of an OS4 icon file."""
    b = open(path, "rb").read()
    form = b.find(b"FORM")
    face = b.find(b"FACE", form)
    w, h = b[face + 8] + 1, b[face + 9] + 1
    out, p = [], form + 12
    while p < len(b) - 8:
        cid = b[p:p + 4]
        size = struct.unpack(">I", b[p + 4:p + 8])[0]
        if cid == b"ARGB":
            raw = zlib.decompress(b[p + 18:p + 8 + size])
            a, r, g, bl = Image.frombytes("RGBA", (w, h), raw[:w * h * 4]).split()  # stored A, R, G, B
            out.append(Image.merge("RGBA", (r, g, bl, a)))
        p += 8 + size + (size & 1)
    return out


def drawer_images(base_path):
    """The plain system drawer with the hex icon over its top, as on other
    games' drawers: (normal, selected)."""
    plain, plain_sel = read_amiga_images(base_path)
    hexsize = 40
    badge = scaled(hexsize)
    x = (plain.width - hexsize) // 2
    out = []
    for base in (plain, plain_sel):
        im = base.copy()
        im.alpha_composite(badge, (x, 0))
        out.append(im)
    return out


def patch_amiga_icon(path, normal, selected):
    """Replaces the ARGB chunks of an existing OS4 icon file, keeping the rest."""
    b = open(path, "rb").read()
    form = b.find(b"FORM")
    assert form > 0 and b[form + 8:form + 12] == b"ICON", path
    p = form + 12
    chunks = []
    while p < form + 8 + struct.unpack(">I", b[form + 4:form + 8])[0]:
        cid = b[p:p + 4]
        size = struct.unpack(">I", b[p + 4:p + 8])[0]
        whole = b[p:p + 8 + size + (size & 1)]
        if cid != b"ARGB":
            chunks.append(whole)
        p += 8 + size + (size & 1)
    chunks.append(argb_chunk(normal))
    chunks.append(argb_chunk(selected))
    body = b"ICON" + b"".join(chunks)
    out = b[:form] + b"FORM" + struct.pack(">I", len(body)) + body
    open(path, "wb").write(out)


def main():
    ap = argparse.ArgumentParser(description="Draws the game's icon for every system.")
    ap.add_argument("--drawer-base", metavar="PATH",
                    help="AmigaOS def_drawer.info to rebuild the drawer icon from")
    args = ap.parse_args()
    root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
    pkg = os.path.join(root, "packaging")
    for sub in ("windows", "linux", "amigaos4"):
        os.makedirs(os.path.join(pkg, sub), exist_ok=True)

    with open(os.path.join(root, "assets", "icon.qoi"), "wb") as f:
        f.write(qoi_encode(scaled(128)))

    sizes = [16, 24, 32, 48, 64, 128, 256]
    imgs = [scaled(s) for s in sizes]
    imgs[-1].save(os.path.join(pkg, "windows", "icon.ico"), sizes=[(s, s) for s in sizes],
                  append_images=imgs[:-1])
    imgs[-1].save(os.path.join(pkg, "linux", "pioneer-strategy-game.png"))

    # AmigaOS: the program icon is the hex; the drawer icon is the system's
    # plain drawer with the hex on top (rebuilt only when --drawer-base is given).
    amiga = os.path.join(pkg, "amigaos4")
    normal = scaled(64)
    selected = selected_version(normal)
    patch_amiga_icon(os.path.join(amiga, "PioneerStrategyGame.info"), normal, selected)
    drawer = os.path.join(amiga, "drawer", "PioneerStrategyGame.info")
    if args.drawer_base:
        d_normal, d_selected = drawer_images(args.drawer_base)
        os.makedirs(os.path.dirname(drawer), exist_ok=True)
        with open(args.drawer_base, "rb") as src, open(drawer, "wb") as dst:
            dst.write(src.read())
        patch_amiga_icon(drawer, d_normal, d_selected)
    else:
        d_normal, d_selected = read_amiga_images(drawer)

    preview = Image.new("RGBA", (sum(sizes) + 20 * len(sizes) + 64 * 4 + 80, 256), (60, 70, 90, 255))
    x = 0
    for im in imgs + [normal, selected, d_normal, d_selected]:
        preview.alpha_composite(im, (x, 0))
        x += im.width + 20
    preview.save(os.path.join(root, "build", "icon_preview.png"))
    print("wrote the icon (preview in build/icon_preview.png)")


if __name__ == "__main__":
    main()
