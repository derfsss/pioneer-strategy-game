#!/usr/bin/env python3
"""Generate Pioneer Strategy Game's placeholder art into assets/.

All art is procedural and deterministic (fixed seeds). Every file can be
replaced by real art with the same name and size. Run:

    python -I tools/art/make_art.py [--out assets] [--sheet path.png]

Images are written as QOI (RGBA). Font atlases are rendered from DejaVu Sans.
"""
import argparse
import math
import os
import random
import struct
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

SS = 4  # supersampling factor for anti-aliased shapes


# --------------------------------------------------------------------------
# QOI encoder
# --------------------------------------------------------------------------
def qoi_encode(img):
    img = img.convert("RGBA")
    w, h = img.size
    data = img.tobytes()
    out = bytearray(b"qoif" + struct.pack(">II", w, h) + bytes([4, 0]))
    index = [(0, 0, 0, 0)] * 64
    prev = (0, 0, 0, 255)
    run = 0
    n = w * h
    for i in range(n):
        px = tuple(data[i * 4:i * 4 + 4])
        if px == prev:
            run += 1
            if run == 62:
                out.append(0xC0 | (run - 1))
                run = 0
            continue
        if run:
            out.append(0xC0 | (run - 1))
            run = 0
        h6 = (px[0] * 3 + px[1] * 5 + px[2] * 7 + px[3] * 11) % 64
        if index[h6] == px:
            out.append(h6)
        else:
            index[h6] = px
            if px[3] == prev[3]:
                dr = (px[0] - prev[0] + 128) % 256 - 128
                dg = (px[1] - prev[1] + 128) % 256 - 128
                db = (px[2] - prev[2] + 128) % 256 - 128
                drg, dbg = dr - dg, db - dg
                if -2 <= dr <= 1 and -2 <= dg <= 1 and -2 <= db <= 1:
                    out.append(0x40 | ((dr + 2) << 4) | ((dg + 2) << 2) | (db + 2))
                elif -32 <= dg <= 31 and -8 <= drg <= 7 and -8 <= dbg <= 7:
                    out.append(0x80 | (dg + 32))
                    out.append(((drg + 8) << 4) | (dbg + 8))
                else:
                    out += bytes([0xFE, px[0], px[1], px[2]])
            else:
                out += bytes([0xFF, px[0], px[1], px[2], px[3]])
        prev = px
    if run:
        out.append(0xC0 | (run - 1))
    out += bytes([0, 0, 0, 0, 0, 0, 0, 1])
    return bytes(out)


# --------------------------------------------------------------------------
# Helpers
# --------------------------------------------------------------------------
def canvas(w, h, color=(0, 0, 0, 0)):
    return Image.new("RGBA", (w * SS, h * SS), color)


def finish(img, w, h):
    return img.resize((w, h), Image.LANCZOS)


def s(v):
    return v * SS


def si(v):
    return max(1, int(round(v * SS)))


def shade(c, f):
    r, g, b = c[:3]
    a = c[3] if len(c) > 3 else 255
    if f >= 1:
        return (min(255, int(r + (255 - r) * (f - 1))), min(255, int(g + (255 - g) * (f - 1))),
                min(255, int(b + (255 - b) * (f - 1))), a)
    return (int(r * f), int(g * f), int(b * f), a)


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def vgradient(w, h, stops):
    """stops: list of (t, color)"""
    img = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(img)
    for y in range(h):
        t = y / max(1, h - 1)
        for i in range(len(stops) - 1):
            if stops[i][0] <= t <= stops[i + 1][0]:
                u = (t - stops[i][0]) / max(1e-6, stops[i + 1][0] - stops[i][0])
                c = lerp(stops[i][1], stops[i + 1][1], u)
                break
        else:
            c = stops[-1][1]
        d.line([(0, y), (w, y)], fill=c)
    return img


def noise(img, rng, amount=14, alpha_only_where=True):
    """Add subtle per-pixel brightness noise (painterly grain)."""
    px = img.load()
    w, h = img.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            n = rng.randint(-amount, amount)
            px[x, y] = (max(0, min(255, r + n)), max(0, min(255, g + n)), max(0, min(255, b + n)), a)
    return img


def hex_points(cx, cy, r):
    return [(cx + r * math.cos(math.radians(30 + 60 * i)), cy + r * math.sin(math.radians(30 + 60 * i)))
            for i in range(6)]


def hex_mask(w, h, inset=0.0):
    """Exact pointy-top hex mask, supersampled then reduced."""
    m = Image.new("L", (w * SS, h * SS), 0)
    d = ImageDraw.Draw(m)
    cx, cy = w * SS / 2, h * SS / 2
    r = h * SS / 2 - inset * SS
    d.polygon(hex_points(cx, cy, r), fill=255)
    return m.resize((w, h), Image.LANCZOS)


def rounded_mask(w, h, rad):
    m = Image.new("L", (w * SS, h * SS), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], radius=rad * SS, fill=255)
    return m.resize((w, h), Image.LANCZOS)


def apply_mask(img, mask):
    r, g, b, a = img.split()
    from PIL import ImageChops
    a = ImageChops.multiply(a, mask)
    return Image.merge("RGBA", (r, g, b, a))


# --------------------------------------------------------------------------
# Terrain hexes (128x148, pointy top)
# --------------------------------------------------------------------------
HW, HH = 128, 148
CALM_R = 22  # keep the centre token area calm


def near_centre(x, y, extra=0):
    return math.hypot(x - HW / 2, y - HH / 2) < CALM_R + extra


def hex_base(top, bottom):
    img = vgradient(HW * SS, HH * SS, [(0, top), (1, bottom)])
    return img


def draw_conifer(d, x, y, size, rng):
    dark = (28 + rng.randint(-6, 6), 78 + rng.randint(-10, 10), 46 + rng.randint(-6, 6), 255)
    light = shade(dark, 1.25)
    trunk = (92, 62, 38, 255)
    d.rectangle([s(x - size * 0.08), s(y), s(x + size * 0.08), s(y + size * 0.25)], fill=trunk)
    for k in range(3):
        ty = y - size * (0.25 + 0.3 * k)
        wdt = size * (0.5 - 0.12 * k)
        d.polygon([(s(x), s(ty - size * 0.45)), (s(x - wdt), s(ty + size * 0.15)), (s(x + wdt), s(ty + size * 0.15))],
                  fill=dark)
        d.polygon([(s(x), s(ty - size * 0.45)), (s(x - wdt * 0.15), s(ty + size * 0.1)),
                   (s(x - wdt), s(ty + size * 0.15))], fill=light)


def tile_forest(rng):
    img = hex_base((92, 138, 72, 255), (54, 98, 50, 255))
    d = ImageDraw.Draw(img)
    trees = []
    for _ in range(140):
        x = rng.uniform(4, HW - 4)
        y = rng.uniform(14, HH - 6)
        if near_centre(x, y, 6):
            continue
        trees.append((y, x))
        if len(trees) >= 26:
            break
    for y, x in sorted(trees):
        draw_conifer(d, x, y, rng.uniform(15, 22), rng)
    return img


def tile_hills(rng):
    img = hex_base((214, 148, 96, 255), (168, 92, 56, 255))
    d = ImageDraw.Draw(img)
    # rolling ridges
    for k in range(6):
        base_y = 20 + k * 24
        col = shade((196, 110, 64, 255), 0.85 + 0.06 * (k % 3))
        pts = [(0, s(base_y + 30))]
        for x in range(0, HW + 8, 8):
            pts.append((s(x), s(base_y + 10 * math.sin(x / 18 + k * 1.7) + rng.uniform(-1, 1))))
        pts.append((s(HW), s(base_y + 30)))
        d.polygon(pts, fill=col)
        d.line(pts[1:-1], fill=shade(col, 1.25), width=si(1))
    # brick pile lower-left and kiln upper-right
    bx, by = 26, 104
    brick = (170, 64, 44, 255)
    for row in range(3):
        for c in range(4 - row):
            x0 = bx + c * 9 + row * 4.5
            y0 = by - row * 5
            d.rectangle([s(x0), s(y0), s(x0 + 8), s(y0 + 4)], fill=brick, outline=(110, 40, 28, 255), width=si(0.6))
    kx, ky = 92, 38
    d.polygon([(s(kx - 10), s(ky + 14)), (s(kx - 7), s(ky - 4)), (s(kx + 7), s(ky - 4)), (s(kx + 10), s(ky + 14))],
              fill=(150, 70, 48, 255), outline=(96, 44, 30, 255), width=si(1))
    d.rectangle([s(kx - 3), s(ky - 12), s(kx + 3), s(ky - 4)], fill=(120, 56, 40, 255))
    d.ellipse([s(kx - 4), s(ky + 4), s(kx + 4), s(ky + 13)], fill=(250, 170, 60, 255))
    for i in range(3):
        d.ellipse([s(kx - 3 + i * 3), s(ky - 20 - i * 6), s(kx + 3 + i * 4), s(ky - 15 - i * 6)],
                  fill=(230, 220, 210, 140))
    return img


def tile_pasture(rng):
    img = hex_base((168, 214, 110, 255), (118, 176, 78, 255))
    d = ImageDraw.Draw(img)
    for _ in range(220):
        x, y = rng.uniform(0, HW), rng.uniform(0, HH)
        d.line([(s(x), s(y)), (s(x + rng.uniform(-1, 1)), s(y - rng.uniform(2, 4)))],
               fill=(96, 150, 62, 255), width=si(0.7))
    # a fence
    d.line([(s(8), s(118)), (s(48), s(130))], fill=(130, 96, 60, 255), width=si(1.5))
    for i in range(5):
        x = 8 + i * 10
        y = 118 + i * 3
        d.line([(s(x), s(y - 5)), (s(x), s(y + 2))], fill=(110, 80, 50, 255), width=si(1.5))
    spots = [(30, 36), (92, 48), (100, 104), (64, 122), (24, 80)]
    for x, y in spots:
        x += rng.uniform(-3, 3)
        y += rng.uniform(-3, 3)
        flip = rng.random() < 0.5
        d.ellipse([s(x - 8), s(y + 3), s(x + 8), s(y + 7)], fill=(80, 130, 56, 120))
        for lx in (-5, -1, 3, 6):
            d.line([(s(x + lx), s(y + 2)), (s(x + lx), s(y + 6))], fill=(60, 50, 44, 255), width=si(1))
        for k in range(5):
            d.ellipse([s(x - 8 + k * 3), s(y - 5 + (k % 2) * 2), s(x - 2 + k * 3), s(y + 3)],
                      fill=(246, 244, 236, 255))
        hx = x + (8 if not flip else -8)
        d.ellipse([s(hx - 3), s(y - 4), s(hx + 3), s(y + 2)], fill=(58, 52, 48, 255))
    return img


def tile_fields(rng):
    img = hex_base((244, 212, 108, 255), (214, 170, 62, 255))
    d = ImageDraw.Draw(img)
    for row in range(-6, 14):
        y0 = row * 12
        col = (226, 186, 72, 255) if row % 2 else (236, 200, 90, 255)
        d.polygon([(0, s(y0)), (s(HW), s(y0 + 40)), (s(HW), s(y0 + 46)), (0, s(y0 + 6))], fill=col)
    for _ in range(600):
        x, y = rng.uniform(0, HW), rng.uniform(0, HH)
        if near_centre(x, y, 2):
            continue
        h = rng.uniform(4, 7)
        d.line([(s(x), s(y)), (s(x + 0.6), s(y - h))], fill=(176, 128, 40, 255), width=si(0.6))
        d.ellipse([s(x - 0.8), s(y - h - 2.4), s(x + 1.8), s(y - h + 0.4)], fill=(250, 222, 120, 255))
    return img


def tile_mountains(rng):
    img = hex_base((176, 184, 196, 255), (112, 118, 130, 255))
    d = ImageDraw.Draw(img)
    peaks = [(30, 46, 26), (96, 40, 28), (64, 20, 20), (22, 116, 20), (104, 112, 22), (64, 138, 16)]
    for px, py, r in peaks:
        base = py + r * 1.3
        body = (120 + rng.randint(-8, 8), 124 + rng.randint(-8, 8), 136, 255)
        d.polygon([(s(px), s(py - r * 0.4)), (s(px - r), s(base)), (s(px + r), s(base))], fill=body)
        d.polygon([(s(px), s(py - r * 0.4)), (s(px + r), s(base)), (s(px + r * 0.15), s(base))],
                  fill=shade(body, 0.75))
        d.polygon([(s(px), s(py - r * 0.4)), (s(px - r * 0.3), s(py + r * 0.1)), (s(px), s(py)),
                   (s(px + r * 0.3), s(py + r * 0.1))], fill=(242, 244, 248, 255))
    for _ in range(18):
        x, y = rng.uniform(10, HW - 10), rng.uniform(20, HH - 10)
        if near_centre(x, y, 4):
            continue
        c = rng.choice([(110, 200, 230, 255), (230, 200, 90, 255), (200, 210, 230, 255)])
        d.polygon([(s(x), s(y - 2)), (s(x + 1.5), s(y)), (s(x), s(y + 2)), (s(x - 1.5), s(y))], fill=c)
    return img


def tile_desert(rng):
    img = hex_base((248, 228, 176, 255), (226, 196, 136, 255))
    d = ImageDraw.Draw(img)
    for k in range(7):
        y = 16 + k * 20
        pts = [(s(x), s(y + 6 * math.sin(x / 22 + k))) for x in range(0, HW + 4, 4)]
        d.line(pts, fill=(212, 178, 118, 255), width=si(1.2))
        d.line([(px, py + s(2)) for px, py in pts], fill=(252, 238, 200, 255), width=si(0.8))
    # cactus
    cx, cy = 92, 104
    g = (88, 142, 76, 255)
    d.rounded_rectangle([s(cx - 3), s(cy - 22), s(cx + 3), s(cy + 8)], radius=si(3), fill=g)
    d.rounded_rectangle([s(cx - 11), s(cy - 12), s(cx - 6), s(cy - 2)], radius=si(2.5), fill=g)
    d.rectangle([s(cx - 9), s(cy - 4), s(cx), s(cy)], fill=g)
    d.rounded_rectangle([s(cx + 6), s(cy - 16), s(cx + 11), s(cy - 6)], radius=si(2.5), fill=g)
    d.rectangle([s(cx), s(cy - 9), s(cx + 9), s(cy - 5)], fill=g)
    d.ellipse([s(cx - 10), s(cy + 6), s(cx + 10), s(cy + 10)], fill=(200, 166, 110, 160))
    # rocks
    for x, y, r in [(30, 40, 6), (38, 44, 4), (24, 110, 5)]:
        d.ellipse([s(x - r), s(y - r * 0.7), s(x + r), s(y + r * 0.7)], fill=(170, 146, 112, 255))
        d.ellipse([s(x - r * 0.7), s(y - r * 0.7), s(x + r * 0.3), s(y)], fill=(196, 176, 140, 255))
    # bleached skull-free: a small dry shrub
    for i in range(6):
        a = math.radians(200 + i * 28)
        d.line([(s(56), s(30)), (s(56 + 7 * math.cos(a)), s(30 + 7 * math.sin(a)))], fill=(150, 120, 80, 255),
               width=si(0.8))
    return img


def make_hex(fn, seed):
    rng = random.Random(seed)
    big = fn(rng)
    img = finish(big, HW, HH)
    noise(img, rng, 6)
    # darker inner edge
    edge = Image.new("RGBA", (HW * SS, HH * SS), (0, 0, 0, 0))
    ed = ImageDraw.Draw(edge)
    pts = hex_points(HW * SS / 2, HH * SS / 2, HH * SS / 2 - s(1.6))
    ed.line(pts + [pts[0]], fill=(40, 30, 20, 120), width=si(3), joint="curve")
    edge = finish(edge, HW, HH)
    img = Image.alpha_composite(img, edge)
    return apply_mask(img, hex_mask(HW, HH))


# --------------------------------------------------------------------------
# Backgrounds
# --------------------------------------------------------------------------
def sea_bg(w=1280, h=720):
    rng = random.Random(101)
    img = vgradient(w, h, [(0, (34, 92, 140, 255)), (0.5, (44, 118, 168, 255)), (1, (30, 80, 128, 255))])
    # radial lightening at centre
    glow = Image.new("L", (w, h), 0)
    gd = ImageDraw.Draw(glow)
    for i in range(40, 0, -1):
        rr = i * 14
        gd.ellipse([w * 0.33 - rr * 1.3, h / 2 - rr, w * 0.33 + rr * 1.3, h / 2 + rr], fill=int(80 * (1 - i / 40)))
    glow = glow.filter(ImageFilter.GaussianBlur(30))
    light = Image.new("RGBA", (w, h), (120, 190, 220, 255))
    img = Image.composite(light, img, glow.point(lambda v: v * 0.6))
    d = ImageDraw.Draw(img)
    for _ in range(420):
        x, y = rng.uniform(0, w), rng.uniform(0, h)
        L = rng.uniform(10, 28)
        a = rng.randint(30, 70)
        pts = [(x + t, y + 2.2 * math.sin(t / L * math.pi)) for t in range(0, int(L), 2)]
        if len(pts) > 1:
            d.line(pts, fill=(200, 230, 245, a), width=1)
    return img


def title_bg(w=1280, h=720):
    rng = random.Random(202)
    sky = vgradient(w, h, [(0, (40, 44, 92, 255)), (0.35, (196, 104, 110, 255)), (0.55, (252, 192, 120, 255)),
                           (0.56, (60, 110, 150, 255)), (1, (22, 58, 96, 255))])
    d = ImageDraw.Draw(sky)
    horizon = int(h * 0.555)
    # sun
    sun = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sun)
    for i in range(18, 0, -1):
        r = 70 + i * 10
        sd.ellipse([w * 0.66 - r, horizon - r, w * 0.66 + r, horizon + r], fill=(255, 220, 150, int(8 + 2 * (18 - i))))
    sd.ellipse([w * 0.66 - 70, horizon - 70, w * 0.66 + 70, horizon + 70], fill=(255, 236, 180, 255))
    sun = sun.crop((0, 0, w, horizon)).filter(ImageFilter.GaussianBlur(2))
    sky.alpha_composite(sun, (0, 0))
    d = ImageDraw.Draw(sky)
    # sun reflection
    for i in range(40):
        y = horizon + 4 + i * 7
        half = 60 - i * 1.2 + rng.uniform(-10, 10)
        if half < 4:
            break
        d.line([(w * 0.66 - half, y), (w * 0.66 + half, y)], fill=(255, 210, 150, 160 - i * 3), width=2)
    # island silhouette (left), hills and settlement shapes
    pts = [(80, horizon + 6)]
    for x in range(80, 760, 10):
        t = (x - 80) / 680
        y = horizon - 150 * math.sin(t * math.pi) ** 1.4 - 40 * math.sin(t * 9) * math.sin(t * math.pi) + rng.uniform(-3, 3)
        pts.append((x, y))
    pts.append((760, horizon + 6))
    d.polygon(pts, fill=(38, 34, 54, 255))
    # trees on ridge
    for x in range(140, 720, 23):
        t = (x - 80) / 680
        y = horizon - 150 * math.sin(t * math.pi) ** 1.4 - 40 * math.sin(t * 9) * math.sin(t * math.pi)
        if rng.random() < 0.5:
            hgt = rng.uniform(14, 26)
            d.polygon([(x, y - hgt), (x - hgt * 0.35, y + 4), (x + hgt * 0.35, y + 4)], fill=(30, 28, 44, 255))
    # a few houses with lit windows
    for x in (330, 372, 520):
        t = (x - 80) / 680
        y = horizon - 150 * math.sin(t * math.pi) ** 1.4 - 40 * math.sin(t * 9) * math.sin(t * math.pi) + 6
        d.rectangle([x - 10, y - 12, x + 10, y + 6], fill=(30, 28, 44, 255))
        d.polygon([(x - 13, y - 12), (x, y - 24), (x + 13, y - 12)], fill=(30, 28, 44, 255))
        d.rectangle([x - 4, y - 7, x + 1, y - 2], fill=(255, 200, 110, 255))
    # small sailboat
    bx, by = 900, horizon + 60
    d.polygon([(bx - 28, by), (bx + 28, by), (bx + 18, by + 12), (bx - 18, by + 12)], fill=(36, 32, 50, 255))
    d.line([(bx, by), (bx, by - 60)], fill=(36, 32, 50, 255), width=3)
    d.polygon([(bx + 2, by - 58), (bx + 2, by - 6), (bx + 34, by - 6)], fill=(46, 40, 62, 255))
    # birds
    for _ in range(7):
        x, y = rng.uniform(760, 1200), rng.uniform(80, 260)
        r = rng.uniform(5, 9)
        d.arc([x - r, y - r / 2, x, y + r / 2], 200, 340, fill=(50, 40, 70, 255), width=2)
        d.arc([x, y - r / 2, x + r, y + r / 2], 200, 340, fill=(50, 40, 70, 255), width=2)
    # wave strokes
    for _ in range(260):
        x, y = rng.uniform(0, w), rng.uniform(horizon + 10, h)
        L = rng.uniform(14, 40)
        d.line([(x, y), (x + L, y)], fill=(140, 190, 220, rng.randint(25, 70)), width=1)
    return sky


# --------------------------------------------------------------------------
# Icons (drawn at arbitrary size into an existing draw at offset)
# --------------------------------------------------------------------------
def icon_brick(d, cx, cy, u):
    brick = (184, 72, 46, 255)
    ol = (100, 36, 22, 255)
    for row in range(3):
        n = 3 - row
        for c in range(n):
            x0 = cx - n * 0.5 * u * 0.62 + c * u * 0.62
            y0 = cy + u * 0.35 - row * u * 0.34
            d.rounded_rectangle([x0, y0, x0 + u * 0.58, y0 + u * 0.3], radius=u * 0.04, fill=brick, outline=ol,
                                width=max(1, int(u * 0.04)))
            d.line([(x0 + u * 0.05, y0 + u * 0.06), (x0 + u * 0.5, y0 + u * 0.06)], fill=(222, 120, 90, 255),
                   width=max(1, int(u * 0.03)))


def icon_lumber(d, cx, cy, u):
    bark = (126, 82, 46, 255)
    ring = (226, 186, 132, 255)
    for i, (dx, dy) in enumerate([(-0.3, 0.2), (0.3, 0.2), (0.0, -0.18)]):
        x, y = cx + dx * u, cy + dy * u
        r = u * 0.27
        d.rectangle([x - u * 0.55, y - r, x, y + r], fill=bark)
        d.ellipse([x - u * 0.55 - r * 0.45, y - r, x - u * 0.55 + r * 0.45, y + r], fill=shade(bark, 0.8))
        d.ellipse([x - r * 0.5, y - r, x + r * 0.5, y + r], fill=ring, outline=shade(bark, 0.7),
                  width=max(1, int(u * 0.04)))
        d.ellipse([x - r * 0.22, y - r * 0.45, x + r * 0.22, y + r * 0.45], outline=(180, 130, 80, 255),
                  width=max(1, int(u * 0.03)))


def icon_wool(d, cx, cy, u):
    for k, (dx, dy) in enumerate([(-0.3, 0.05), (-0.1, -0.15), (0.12, -0.12), (0.3, 0.05), (0.0, 0.12),
                                  (-0.18, 0.2), (0.18, 0.2)]):
        r = u * 0.2
        x, y = cx + dx * u, cy + dy * u
        d.ellipse([x - r, y - r, x + r, y + r], fill=(250, 248, 240, 255), outline=(190, 186, 176, 255),
                  width=max(1, int(u * 0.03)))
    d.ellipse([cx + u * 0.32, cy - u * 0.16, cx + u * 0.56, cy + u * 0.1], fill=(60, 54, 50, 255))
    for lx in (-0.25, -0.05, 0.12, 0.28):
        d.line([(cx + lx * u, cy + u * 0.33), (cx + lx * u, cy + u * 0.5)], fill=(60, 54, 50, 255),
               width=max(1, int(u * 0.07)))


def icon_grain(d, cx, cy, u):
    stalk = (170, 120, 40, 255)
    head = (244, 204, 90, 255)
    for ang in (-22, 0, 22):
        a = math.radians(ang - 90)
        x1, y1 = cx + math.cos(a) * u * 0.55, cy + u * 0.1 + math.sin(a) * u * 0.55
        d.line([(cx, cy + u * 0.5), (x1, y1)], fill=stalk, width=max(1, int(u * 0.06)))
        for k in range(4):
            t = 0.45 + k * 0.15
            px = cx + (x1 - cx) * t
            py = cy + u * 0.5 + (y1 - cy - u * 0.5) * t
            for side in (-1, 1):
                d.ellipse([px + side * u * 0.08 - u * 0.07, py - u * 0.09, px + side * u * 0.08 + u * 0.07,
                           py + u * 0.05], fill=head, outline=(190, 140, 50, 255), width=max(1, int(u * 0.02)))
    d.line([(cx - u * 0.12, cy + u * 0.28), (cx + u * 0.12, cy + u * 0.28)], fill=(150, 90, 50, 255),
           width=max(1, int(u * 0.08)))


def icon_ore(d, cx, cy, u):
    rock = (106, 110, 124, 255)
    d.polygon([(cx - u * 0.5, cy + u * 0.35), (cx - u * 0.35, cy - u * 0.15), (cx - u * 0.05, cy - u * 0.4),
               (cx + u * 0.35, cy - u * 0.25), (cx + u * 0.5, cy + u * 0.35)], fill=rock, outline=(60, 62, 72, 255),
              width=max(1, int(u * 0.04)))
    d.polygon([(cx - u * 0.05, cy - u * 0.4), (cx + u * 0.35, cy - u * 0.25), (cx + u * 0.5, cy + u * 0.35),
               (cx + u * 0.1, cy + u * 0.35)], fill=shade(rock, 0.78))
    for (dx, dy, r, c) in [(-0.18, 0.05, 0.12, (120, 210, 240, 255)), (0.15, -0.08, 0.09, (240, 210, 110, 255)),
                           (0.05, 0.18, 0.08, (200, 220, 240, 255))]:
        x, y = cx + dx * u, cy + dy * u
        d.polygon([(x, y - r * u), (x + r * u * 0.8, y), (x, y + r * u), (x - r * u * 0.8, y)], fill=c,
                  outline=(255, 255, 255, 200))


def icon_any(d, cx, cy, u):
    d.ellipse([cx - u * 0.5, cy - u * 0.5, cx + u * 0.5, cy + u * 0.5], fill=(240, 232, 210, 255),
              outline=(120, 96, 60, 255), width=max(1, int(u * 0.07)))
    w = max(1, int(u * 0.12))
    d.arc([cx - u * 0.2, cy - u * 0.32, cx + u * 0.2, cy + u * 0.05], 180, 410, fill=(90, 64, 36, 255), width=w)
    d.line([(cx + u * 0.03, cy + u * 0.03), (cx, cy + u * 0.14)], fill=(90, 64, 36, 255), width=w)
    d.ellipse([cx - u * 0.07, cy + u * 0.22, cx + u * 0.07, cy + u * 0.36], fill=(90, 64, 36, 255))


ICONS = {"brick": icon_brick, "lumber": icon_lumber, "wool": icon_wool, "grain": icon_grain, "ore": icon_ore,
         "any": icon_any}


def make_icon(name, size=28):
    img = canvas(size, size)
    d = ImageDraw.Draw(img)
    ICONS[name](d, s(size / 2), s(size / 2), s(size * 0.92))
    return finish(img, size, size)


# --------------------------------------------------------------------------
# Cards (56x80)
# --------------------------------------------------------------------------
CW, CH = 56, 80
RES_COL = {"brick": (214, 120, 80), "lumber": (92, 146, 78), "wool": (176, 222, 132), "grain": (246, 210, 104),
           "ore": (150, 160, 180)}


def card_frame(fill, border, inner=None):
    img = canvas(CW, CH)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([0, 0, s(CW) - 1, s(CH) - 1], radius=si(6), fill=border)
    d.rounded_rectangle([s(2.5), s(2.5), s(CW - 2.5), s(CH - 2.5)], radius=si(4.5), fill=fill)
    if inner:
        d.rounded_rectangle([s(5), s(5), s(CW - 5), s(CH - 5)], radius=si(3), outline=inner, width=si(1))
    return img, d


def make_res_card(name, seed):
    c = RES_COL[name]
    img, d = card_frame(c + (255,), (250, 244, 228, 255), shade(c + (255,), 0.75))
    # soft pattern
    rng = random.Random(seed)
    for _ in range(30):
        x, y = rng.uniform(6, CW - 6), rng.uniform(6, CH - 6)
        r = rng.uniform(1, 3)
        d.ellipse([s(x - r), s(y - r), s(x + r), s(y + r)], fill=shade(c + (255,), 1.12))
    d.ellipse([s(CW / 2 - 21), s(CH / 2 - 21), s(CW / 2 + 21), s(CH / 2 + 21)], fill=(252, 248, 236, 230),
              outline=shade(c + (255,), 0.7), width=si(1))
    ICONS[name](d, s(CW / 2), s(CH / 2), s(27))
    img = finish(img, CW, CH)
    return apply_mask(img, rounded_mask(CW, CH, 6))


PARCH = (238, 224, 190, 255)
DEV_BORDER = (110, 72, 44, 255)


def draw_ranger(d, cx, cy, u):
    cloak = (56, 92, 66, 255)
    skin = (232, 190, 150, 255)
    # spear
    d.line([(cx + u * 0.32, cy - u * 0.62), (cx + u * 0.32, cy + u * 0.62)], fill=(110, 76, 44, 255), width=int(u * 0.05))
    d.polygon([(cx + u * 0.32, cy - u * 0.78), (cx + u * 0.26, cy - u * 0.6), (cx + u * 0.38, cy - u * 0.6)],
              fill=(190, 196, 206, 255))
    # body (cloak)
    d.polygon([(cx - u * 0.05, cy - u * 0.2), (cx - u * 0.32, cy + u * 0.62), (cx + u * 0.26, cy + u * 0.62),
               (cx + u * 0.12, cy - u * 0.2)], fill=cloak)
    # head + hood
    d.ellipse([cx - u * 0.13, cy - u * 0.46, cx + u * 0.15, cy - u * 0.18], fill=skin)
    d.arc([cx - u * 0.17, cy - u * 0.52, cx + u * 0.19, cy - u * 0.12], 180, 360, fill=shade(cloak, 0.8),
          width=int(u * 0.07))
    # shield (round, with a star-like rosette, not a cross)
    sx, sy, r = cx - u * 0.22, cy + u * 0.18, u * 0.24
    d.ellipse([sx - r, sy - r, sx + r, sy + r], fill=(150, 60, 50, 255), outline=(220, 190, 110, 255),
              width=int(u * 0.04))
    for k in range(8):
        a = math.radians(k * 45)
        d.line([(sx, sy), (sx + math.cos(a) * r * 0.7, sy + math.sin(a) * r * 0.7)], fill=(220, 190, 110, 255),
               width=max(1, int(u * 0.025)))
    d.ellipse([sx - r * 0.2, sy - r * 0.2, sx + r * 0.2, sy + r * 0.2], fill=(220, 190, 110, 255))


def draw_trail(d, cx, cy, u):
    d.polygon([(cx - u * 0.1, cy - u * 0.5), (cx + u * 0.1, cy - u * 0.5), (cx + u * 0.5, cy + u * 0.62),
               (cx - u * 0.45, cy + u * 0.62)], fill=(196, 160, 110, 255))
    for k in range(5):
        t = k / 5
        y = cy - u * 0.4 + t * u * 0.95
        hw = u * (0.06 + 0.4 * t)
        d.rectangle([cx - hw * 0.15, y, cx + hw * 0.15, y + u * 0.06], fill=(150, 116, 74, 255))
    d.line([(cx - u * 0.42, cy - u * 0.05), (cx - u * 0.42, cy + u * 0.5)], fill=(110, 76, 44, 255), width=int(u * 0.06))
    d.polygon([(cx - u * 0.6, cy - u * 0.2), (cx - u * 0.18, cy - u * 0.2), (cx - u * 0.08, cy - u * 0.1),
               (cx - u * 0.18, cy), (cx - u * 0.6, cy)], fill=(176, 120, 70, 255), outline=(110, 76, 44, 255))
    for x in (0.38, 0.52):
        draw_conifer_abs(d, cx + u * x, cy - u * 0.15, u * 0.35)


def draw_conifer_abs(d, x, y, size):
    dark = (40, 96, 56, 255)
    d.rectangle([x - size * 0.06, y, x + size * 0.06, y + size * 0.25], fill=(92, 62, 38, 255))
    for k in range(3):
        ty = y - size * 0.3 * k
        wdt = size * (0.45 - 0.1 * k)
        d.polygon([(x, ty - size * 0.45), (x - wdt, ty + size * 0.1), (x + wdt, ty + size * 0.1)], fill=dark)


def draw_basket(d, cx, cy, u):
    # overflowing produce
    for (dx, dy, r, c) in [(-0.3, -0.12, 0.17, (220, 70, 60, 255)), (-0.05, -0.25, 0.19, (246, 204, 90, 255)),
                           (0.25, -0.15, 0.17, (130, 180, 80, 255)), (0.05, -0.05, 0.16, (230, 140, 60, 255)),
                           (-0.2, 0.02, 0.14, (180, 90, 160, 255))]:
        x, y = cx + dx * u, cy + dy * u
        d.ellipse([x - r * u, y - r * u, x + r * u, y + r * u], fill=c, outline=shade(c, 0.7))
    # wheat stalk sticking out
    d.line([(cx + u * 0.3, cy), (cx + u * 0.5, cy - u * 0.55)], fill=(200, 150, 60, 255), width=int(u * 0.04))
    d.ellipse([cx + u * 0.43, cy - u * 0.7, cx + u * 0.57, cy - u * 0.48], fill=(246, 204, 90, 255))
    # basket
    b = (170, 116, 60, 255)
    d.polygon([(cx - u * 0.5, cy + u * 0.02), (cx + u * 0.5, cy + u * 0.02), (cx + u * 0.38, cy + u * 0.55),
               (cx - u * 0.38, cy + u * 0.55)], fill=b, outline=shade(b, 0.65))
    for k in range(4):
        y = cy + u * (0.1 + k * 0.12)
        d.line([(cx - u * 0.46 + k * u * 0.03, y), (cx + u * 0.46 - k * u * 0.03, y)], fill=shade(b, 0.7),
               width=max(1, int(u * 0.025)))
    d.rectangle([cx - u * 0.52, cy - u * 0.02, cx + u * 0.52, cy + u * 0.06], fill=shade(b, 0.85))


def draw_scales(d, cx, cy, u):
    gold = (206, 160, 60, 255)
    dark = (120, 86, 36, 255)
    d.line([(cx, cy - u * 0.5), (cx, cy + u * 0.45)], fill=dark, width=int(u * 0.06))
    d.polygon([(cx - u * 0.25, cy + u * 0.6), (cx + u * 0.25, cy + u * 0.6), (cx, cy + u * 0.42)], fill=dark)
    d.line([(cx - u * 0.48, cy - u * 0.35), (cx + u * 0.48, cy - u * 0.45)], fill=dark, width=int(u * 0.05))
    for sx, sy in ((cx - u * 0.48, cy - u * 0.35), (cx + u * 0.48, cy - u * 0.45)):
        d.line([(sx, sy), (sx - u * 0.16, sy + u * 0.3)], fill=dark, width=max(1, int(u * 0.02)))
        d.line([(sx, sy), (sx + u * 0.16, sy + u * 0.3)], fill=dark, width=max(1, int(u * 0.02)))
        d.chord([sx - u * 0.2, sy + u * 0.18, sx + u * 0.2, sy + u * 0.42], 0, 180, fill=gold, outline=dark)
    # coins on left pan
    for k in range(3):
        x, y = cx - u * 0.48, cy - u * 0.08 - k * u * 0.07
        d.ellipse([x - u * 0.12, y - u * 0.04, x + u * 0.12, y + u * 0.04], fill=(240, 200, 80, 255), outline=dark)
    d.ellipse([cx - u * 0.06, cy - u * 0.56, cx + u * 0.06, cy - u * 0.44], fill=gold)


def draw_tower(d, cx, cy, u):
    stone = (196, 186, 166, 255)
    dk = shade(stone, 0.7)
    d.rectangle([cx - u * 0.2, cy - u * 0.3, cx + u * 0.2, cy + u * 0.6], fill=stone, outline=dk)
    for k in range(3):
        x = cx - u * 0.24 + k * u * 0.18
        d.rectangle([x, cy - u * 0.42, x + u * 0.12, cy - u * 0.3], fill=stone, outline=dk)
    d.rectangle([cx - u * 0.26, cy - u * 0.32, cx + u * 0.26, cy - u * 0.26], fill=dk)
    d.chord([cx - u * 0.07, cy + u * 0.32, cx + u * 0.07, cy + u * 0.6], 180, 360, fill=(80, 56, 40, 255))
    d.rectangle([cx - u * 0.07, cy + u * 0.46, cx + u * 0.07, cy + u * 0.6], fill=(80, 56, 40, 255))
    d.rectangle([cx - u * 0.05, cy - u * 0.12, cx + u * 0.05, cy + u * 0.04], fill=(255, 210, 110, 255))
    # pennant
    d.line([(cx, cy - u * 0.42), (cx, cy - u * 0.75)], fill=dk, width=max(1, int(u * 0.03)))
    d.polygon([(cx, cy - u * 0.75), (cx + u * 0.28, cy - u * 0.67), (cx, cy - u * 0.58)], fill=(190, 60, 60, 255))
    # laurel sprigs
    for side in (-1, 1):
        for k in range(4):
            x = cx + side * (u * 0.36 + k * u * 0.02)
            y = cy + u * 0.45 - k * u * 0.18
            d.ellipse([x - u * 0.06, y - u * 0.08, x + u * 0.06, y + u * 0.02], fill=(110, 150, 70, 255))


DEV_ART = {"knight": draw_ranger, "roadbuilding": draw_trail, "plenty": draw_basket, "monopoly": draw_scales,
           "vp": draw_tower}
DEV_BAND = {"knight": (120, 70, 140, 255), "roadbuilding": (70, 130, 80, 255), "plenty": (70, 130, 80, 255),
            "monopoly": (70, 130, 80, 255), "vp": (210, 130, 50, 255)}


def make_dev_card(name):
    img, d = card_frame(PARCH, DEV_BORDER)
    band = DEV_BAND[name]
    d.rounded_rectangle([s(4.5), s(4.5), s(CW - 4.5), s(CH - 4.5)], radius=si(3), outline=band, width=si(1.5))
    d.ellipse([s(CW / 2 - 22), s(CH / 2 - 26), s(CW / 2 + 22), s(CH / 2 + 18)], fill=shade(PARCH, 1.15))
    DEV_ART[name](d, s(CW / 2), s(CH / 2 - 4), s(40))
    d.rectangle([s(8), s(CH - 13), s(CW - 8), s(CH - 9)], fill=band)
    img = finish(img, CW, CH)
    return apply_mask(img, rounded_mask(CW, CH, 6))


def make_card_back():
    img, d = card_frame((70, 50, 36, 255), (238, 224, 190, 255))
    stripes = Image.new("RGBA", img.size, (0, 0, 0, 0))
    sd = ImageDraw.Draw(stripes)
    for k in range(-10, 20):
        sd.line([(s(k * 6), 0), (s(k * 6 + 40), s(CH))], fill=(82, 60, 42, 255), width=si(1.5))
    inner = Image.new("L", img.size, 0)
    ImageDraw.Draw(inner).rounded_rectangle([s(2.5), s(2.5), s(CW - 2.5), s(CH - 2.5)], radius=si(4.5), fill=255)
    img = Image.composite(stripes, img, Image.composite(stripes.getchannel("A"), Image.new("L", img.size, 0), inner))
    d = ImageDraw.Draw(img)
    cx, cy = s(CW / 2), s(CH / 2)
    # compass rose emblem
    d.ellipse([cx - s(16), cy - s(16), cx + s(16), cy + s(16)], fill=(60, 42, 30, 255), outline=(220, 180, 100, 255),
              width=si(1.5))
    for k in range(8):
        a = math.radians(k * 45 - 90)
        L = s(14) if k % 2 == 0 else s(8)
        a1, a2 = a + math.radians(90), a - math.radians(90)
        w = s(3)
        d.polygon([(cx + math.cos(a) * L, cy + math.sin(a) * L), (cx + math.cos(a1) * w, cy + math.sin(a1) * w),
                   (cx + math.cos(a2) * w, cy + math.sin(a2) * w)],
                  fill=(236, 200, 120, 255) if k % 2 == 0 else (190, 150, 90, 255))
    d.ellipse([cx - s(2), cy - s(2), cx + s(2), cy + s(2)], fill=(60, 42, 30, 255))
    img = finish(img, CW, CH)
    return apply_mask(img, rounded_mask(CW, CH, 6))


# --------------------------------------------------------------------------
# Robber (40x56): hooded bandit silhouette
# --------------------------------------------------------------------------
def make_robber():
    W, H = 40, 56
    img = canvas(W, H)
    d = ImageDraw.Draw(img)
    body = (36, 32, 40, 255)
    hi = (70, 64, 78, 255)
    # shadow
    d.ellipse([s(6), s(H - 7), s(W - 6), s(H - 1)], fill=(0, 0, 0, 90))
    # cloak (bell shape)
    d.polygon([(s(20), s(12)), (s(6), s(H - 4)), (s(W - 6), s(H - 4))], fill=body)
    d.chord([s(6), s(H - 10), s(W - 6), s(H)], 0, 180, fill=body)
    # hood
    d.ellipse([s(10), s(2), s(30), s(26)], fill=body)
    d.polygon([(s(20), s(0)), (s(14), s(6)), (s(26), s(6))], fill=body)
    # face shadow and eyes
    d.ellipse([s(13.5), s(9), s(26.5), s(22)], fill=(14, 12, 16, 255))
    d.ellipse([s(15.5), s(14), s(18.5), s(16)], fill=(240, 200, 90, 255))
    d.ellipse([s(21.5), s(14), s(24.5), s(16)], fill=(240, 200, 90, 255))
    # rim light
    d.arc([s(10), s(2), s(30), s(26)], 200, 300, fill=hi, width=si(1.2))
    d.line([(s(14), s(26)), (s(8), s(H - 6))], fill=hi, width=si(1.2))
    # sack over shoulder
    d.ellipse([s(25), s(24), s(36), s(36)], fill=(120, 96, 64, 255), outline=(70, 54, 36, 255), width=si(1))
    d.line([(s(28), s(25)), (s(24), s(20))], fill=(70, 54, 36, 255), width=si(1.5))
    return finish(img, W, H)


# --------------------------------------------------------------------------
# Fonts
# --------------------------------------------------------------------------
def make_font(path, size, atlas_w=512):
    font = ImageFont.truetype(path, size)
    ascent, descent = font.getmetrics()
    lineheight = ascent + descent
    glyphs = []
    pad = 1
    for code in range(32, 127):
        ch = chr(code)
        bbox = font.getbbox(ch)  # relative to pen at (0,0) with anchor 'la' (left, ascender)
        adv = int(round(font.getlength(ch)))
        if bbox[2] <= bbox[0] or bbox[3] <= bbox[1]:
            glyphs.append((code, None, 0, 0, 0, 0, adv))
            continue
        w, h = bbox[2] - bbox[0], bbox[3] - bbox[1]
        g = Image.new("L", (w, h), 0)
        ImageDraw.Draw(g).text((-bbox[0], -bbox[1]), ch, font=font, fill=255)
        glyphs.append((code, g, w, h, bbox[0], bbox[1], adv))
    # shelf packing
    x = y = 0
    row_h = 0
    places = {}
    for code, g, w, h, *_ in glyphs:
        if g is None:
            places[code] = (0, 0)
            continue
        if x + w + pad > atlas_w:
            x = 0
            y += row_h + pad
            row_h = 0
        places[code] = (x, y)
        x += w + pad
        row_h = max(row_h, h)
    atlas_h = 1
    while atlas_h < y + row_h + pad:
        atlas_h *= 2
    atlas = Image.new("RGBA", (atlas_w, atlas_h), (255, 255, 255, 0))
    lines = ["lineheight %d ascent %d" % (lineheight, ascent)]
    for code, g, w, h, xo, yo, adv in glyphs:
        px, py = places[code]
        if g is not None:
            white = Image.new("RGBA", (w, h), (255, 255, 255, 255))
            white.putalpha(g)
            atlas.paste(white, (px, py))
        lines.append("%d %d %d %d %d %d %d %d" % (code, px, py, w, h, xo, yo, adv))
    return atlas, "\n".join(lines) + "\n"


FONT_LICENSE = """Fonts: the font14/font18/font28b atlases in this folder are rendered from
DejaVu Sans and DejaVu Sans Bold.

DejaVu fonts are derived from the Bitstream Vera fonts and are released under
a free licence (the Bitstream Vera licence with the DejaVu changes placed in
the public domain), which permits use, copying, modification and
redistribution, including as part of other software, provided the fonts are
not sold on their own. Full licence text:
https://dejavu-fonts.github.io/License.html
"""


# --------------------------------------------------------------------------
# Build
# --------------------------------------------------------------------------
def build(out):
    os.makedirs(out, exist_ok=True)
    files = []

    def save(name, img):
        with open(os.path.join(out, name), "wb") as f:
            f.write(qoi_encode(img))
        files.append((name, img))

    tiles = [("hills", tile_hills), ("forest", tile_forest), ("pasture", tile_pasture), ("fields", tile_fields),
             ("mountains", tile_mountains), ("desert", tile_desert)]
    for i, (name, fn) in enumerate(tiles):
        save("hex_%s.qoi" % name, make_hex(fn, 1000 + i))
    save("sea.qoi", sea_bg())
    save("title_bg.qoi", title_bg())
    for i, name in enumerate(["brick", "lumber", "wool", "grain", "ore"]):
        save("card_%s.qoi" % name, make_res_card(name, 2000 + i))
    for name in ["knight", "roadbuilding", "plenty", "monopoly", "vp"]:
        save("card_%s.qoi" % name, make_dev_card(name))
    save("card_back.qoi", make_card_back())
    for name in ["brick", "lumber", "wool", "grain", "ore", "any"]:
        save("icon_%s.qoi" % name, make_icon(name))
    save("robber.qoi", make_robber())

    readme = ["# Pioneer Strategy Game assets", "",
              "Every file here is generated by `tools/art/make_art.py` (procedural placeholder",
              "art, deterministic). Any image can be replaced by real art with the same name and",
              "size. Images are QOI, RGBA.", "",
              "| File | Size | What |", "|---|---|---|"]
    desc = {
        "hex_": "terrain hex, pointy top, transparent outside the hex; centre kept calm for the number token",
        "sea": "game background", "title_bg": "title screen background (no text)",
        "card_back": "development card back", "card_": "card face", "icon_": "resource icon, transparent",
        "robber": "bandit piece, transparent",
    }
    for name, img in files:
        stem = name[:-4]
        what = next(v for k, v in desc.items() if stem == k or stem.startswith(k))
        readme.append("| `%s` | %dx%d | %s |" % (name, img.size[0], img.size[1], what))
    readme.append("| `icon.qoi` | 128x128 | the window icon (written by `tools/art/make_icon.py`) |")
    readme += ["", "The fonts (`font14`, `font18`, `font28b` and `FONT-LICENSE.txt`) come from",
               "tabletop-kit (`kit/assets/`); the build copies them in beside these files.", ""]
    # The "## Audio" section is maintained by hand (the sounds come from
    # tools/audio/make_audio.py); keep it when rewriting the file.
    path = os.path.join(out, "README.md")
    audio = ""
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            old = f.read()
        if "\n## Audio" in old:
            audio = old[old.index("\n## Audio"):]
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(readme) + audio)
    return files


def build_fonts(out):
    """Writes the DejaVu Sans font atlases that tabletop-kit ships (its
    assets/ folder), with their metrics and FONT-LICENSE.txt.

    Metrics .txt: first line `lineheight <n> ascent <n>`, then one line per
    ASCII glyph 32..126: `<code> <x> <y> <w> <h> <xoff> <yoff> <advance>`;
    xoff/yoff place the glyph's top-left relative to the pen at the top of
    the line."""
    os.makedirs(out, exist_ok=True)
    fonts_dir = os.environ.get("WINDIR", r"C:\Windows") + r"\Fonts"
    reg = os.path.join(fonts_dir, "DejaVuSans.ttf")
    bold = os.path.join(fonts_dir, "DejaVuSans-Bold.ttf")
    for path in (reg, bold):
        if not os.path.exists(path):
            sys.exit("missing font: " + path)
    for name, path, size in [("font14", reg, 14), ("font18", reg, 18), ("font28b", bold, 28)]:
        atlas, meta = make_font(path, size)
        with open(os.path.join(out, name + ".qoi"), "wb") as f:
            f.write(qoi_encode(atlas))
        with open(os.path.join(out, name + ".txt"), "w", encoding="ascii", newline="\n") as f:
            f.write(meta)
    with open(os.path.join(out, "FONT-LICENSE.txt"), "w", encoding="ascii", newline="\n") as f:
        f.write(FONT_LICENSE)


def contact_sheet(files, path):
    small = [(n, i) for n, i in files if i.size[0] <= 600]
    big = [(n, i) for n, i in files if i.size[0] > 600]
    sheet = Image.new("RGBA", (1400, 1400), (60, 60, 70, 255))
    x, y, rowh = 10, 10, 0
    for n, img in small:
        im = img if not n.startswith(("card_", "icon_", "robber")) else img.resize(
            (img.size[0] * 2, img.size[1] * 2), Image.NEAREST)
        if x + im.size[0] > 1390:
            x, y = 10, y + rowh + 10
            rowh = 0
        sheet.alpha_composite(im, (x, y))
        x += im.size[0] + 10
        rowh = max(rowh, im.size[1])
    y += rowh + 10
    for n, img in big:
        im = img.resize((640, 360))
        sheet.alpha_composite(im, (10 + 650 * big.index((n, img)), y))
    sheet.save(path)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.normpath(os.path.join(here, "..", "..", "assets")))
    ap.add_argument("--sheet", default=None)
    ap.add_argument("--fonts", metavar="DIR", default=None,
                    help="also write the font atlases (they belong to tabletop-kit's assets/) to DIR")
    a = ap.parse_args()
    if a.fonts:
        build_fonts(a.fonts)
        print("wrote the fonts to %s" % a.fonts)
    files = build(a.out)
    if a.sheet:
        contact_sheet(files, a.sheet)
    print("wrote %d images to %s" % (len(files), a.out))


if __name__ == "__main__":
    main()
