#!/usr/bin/env python3
"""Renders the dux app icon in every format the build needs.

    pip install cairocffi pillow
    python3 packaging/make_icons.py

Outputs:
    packaging/icons/dux.png        1024x1024 master
    packaging/icons/dux-256.png    Linux desktop icon
    packaging/icons/dux.ico        Windows (16..256)
    packaging/icons/dux.icns       macOS
    assets/icons/icon_{32,64,128}.rgba  raw RGBA for the window icon (embedded)
"""
import io
import math
import random
from pathlib import Path

import cairocffi as cairo
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "packaging" / "icons"
RAW = ROOT / "assets" / "icons"


def hexrgb(h, a=1.0):
    h = h.lstrip("#")
    return (int(h[0:2], 16) / 255, int(h[2:4], 16) / 255, int(h[4:6], 16) / 255, a)


def rounded_rect(ctx, x, y, w, h, r):
    ctx.new_sub_path()
    ctx.arc(x + w - r, y + r, r, -math.pi / 2, 0)
    ctx.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    ctx.arc(x + r, y + h - r, r, math.pi / 2, math.pi)
    ctx.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2)
    ctx.close_path()


def render(size):
    s = size / 1024.0
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size)
    ctx = cairo.Context(surf)
    ctx.scale(s, s)

    # Tile with a soft shadow
    m, r = 96, 200
    ctx.save()
    for i in range(14):
        a = 0.022 * (1 - i / 14)
        rounded_rect(ctx, m - i * 2, m + 14 - i, 1024 - 2 * m + i * 4, 1024 - 2 * m + i * 2, r + i)
        ctx.set_source_rgba(0, 0, 0, a)
        ctx.fill()
    ctx.restore()

    rounded_rect(ctx, m, m, 1024 - 2 * m, 1024 - 2 * m, r)
    ctx.save()
    ctx.clip()
    g = cairo.LinearGradient(0, m, 0, 1024 - m)
    g.add_color_stop_rgba(0, *hexrgb("#1D1350"))
    g.add_color_stop_rgba(1, *hexrgb("#0A0720"))
    ctx.set_source(g)
    ctx.paint()
    for cx, cy, rad, col in ((250, 220, 560, "#7C3AED"), (860, 900, 520, "#0891B2")):
        rg = cairo.RadialGradient(cx, cy, 0, cx, cy, rad)
        rg.add_color_stop_rgba(0, *hexrgb(col, 0.55))
        rg.add_color_stop_rgba(1, *hexrgb(col, 0.0))
        ctx.set_source(rg)
        ctx.paint()
    rnd = random.Random(7)
    for _ in range(70):
        x, y = rnd.uniform(m, 1024 - m), rnd.uniform(m, 1024 - m)
        k = rnd.random()
        ctx.arc(x, y, 1.5 + 3.5 * k * k, 0, 2 * math.pi)
        ctx.set_source_rgba(1, 1, 1, 0.15 + 0.5 * k * k)
        ctx.fill()
    ctx.restore()

    # Logo mark: a disk-usage ring
    c = 512
    R = 300
    th = 74
    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    parts = [(0.44, "#8B5CF6"), (0.26, "#22D3EE"), (0.18, "#F472B6"), (0.12, "#FBBF24")]
    gap = 0.16
    a = -math.pi / 2
    for frac, col in parts:
        span = frac * 2 * math.pi
        ctx.set_line_width(th)
        # glow
        ctx.set_source_rgba(*hexrgb(col, 0.25))
        ctx.set_line_width(th + 26)
        ctx.arc(c, c, R - th / 2, a + gap, a + span - gap)
        ctx.stroke()
        ctx.set_line_width(th)
        ctx.set_source_rgba(*hexrgb(col))
        ctx.arc(c, c, R - th / 2, a + gap, a + span - gap)
        ctx.stroke()
        a += span

    r2, th2 = R * 0.56, 46
    a = -math.pi / 2
    ctx.set_line_width(th2)
    ctx.set_source_rgba(1, 1, 1, 0.92)
    ctx.arc(c, c, r2, a + 0.12, a + math.pi * 1.25 - 0.12)
    ctx.stroke()
    ctx.set_source_rgba(1, 1, 1, 0.28)
    ctx.arc(c, c, r2, a + math.pi * 1.25 + 0.12, a + 2 * math.pi - 0.12)
    ctx.stroke()

    ctx.arc(c, c, R * 0.17, 0, 2 * math.pi)
    ctx.set_source_rgba(*hexrgb("#22D3EE"))
    ctx.fill()
    ctx.arc(c, c, R * 0.075, 0, 2 * math.pi)
    ctx.set_source_rgba(*hexrgb("#0B0820"))
    ctx.fill()

    buf = io.BytesIO()
    surf.write_to_png(buf)
    buf.seek(0)
    return Image.open(buf).convert("RGBA")


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    RAW.mkdir(parents=True, exist_ok=True)
    master = render(1024)
    master.save(OUT / "dux.png")
    render(256).save(OUT / "dux-256.png")
    sizes = [16, 24, 32, 48, 64, 128, 256]
    render(256).save(OUT / "dux.ico", sizes=[(n, n) for n in sizes])
    master.save(OUT / "dux.icns")
    for n in (32, 64, 128):
        (RAW / f"icon_{n}.rgba").write_bytes(render(n).tobytes())
    print("icons written to", OUT, "and", RAW)


if __name__ == "__main__":
    main()
