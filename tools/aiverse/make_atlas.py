#!/usr/bin/env python3
"""Map image of the field book's expedition page (docs/atlas.js drawMap), baked from the generated map.

The original draws the terrain into a canvas every time the book opens: water in teal, land toned by elevation with
a little hash noise and contour steps, a faint 80 px grid. The AIVERSE HUD shows a picture, so this bakes the same
palette for the whole map (taiga/maps/taiga.json + .r16) into taiga/ui/atlas.png, north (+X) up and east (+Z) right
as in the original. The view script puts the markers over it in map metres. Run after make_map.mjs.
"""
import json
import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
TAIGA = ROOT / "taiga"
SCALE = 2  # metres per pixel


def imul(a, b):
    return ((a & 0xFFFFFFFF) * (b & 0xFFFFFFFF)) & 0xFFFFFFFF


def hash3(i, j, s):  # world.js hash
    h = imul(i, 0x1F1F1F1F) ^ imul(j, 0x6593A3B5) ^ (s & 0xFFFFFFFF)
    h = imul(h ^ (h >> 16), 0x7FEB352D)
    h = imul(h ^ (h >> 15), 0x846CA68B)
    return (h ^ (h >> 16)) & 0xFFFFFFFF


def main():
    m = json.loads((TAIGA / "maps" / "taiga.json").read_text())
    size = m["size"][0]
    rows = m["terrain"]["rows"]
    raw = (TAIGA / m["terrain"]["cornersFile"]).read_bytes()
    n = size + 1
    corners = struct.unpack("<%dh" % (n * n), raw[: 2 * n * n])

    def height(cx, cz):  # metres at a corner
        cx = max(0, min(size, cx))
        cz = max(0, min(size, cz))
        return corners[cz * n + cx] / 16.0

    w = size // SCALE
    # Picture axes: rows go from north (+X, top) to south, columns from west (-Z) to east (+Z).
    img = Image.new("RGB", (w, w))
    px = img.load()
    for row in range(w):
        cx = size - 1 - row * SCALE
        last = 0.0
        for col in range(w):
            cz = col * SCALE
            h = height(cx, cz)
            wet = rows[cz][cx] == "=" if cz < len(rows) and cx < len(rows[cz]) else False
            ink = h * 4 + min(18, (h - last) * 13) + hash3(col, row, 62) % 9
            contour = 11 if col and int(last // 2) != int(h // 2) else 0
            tone = ink - contour
            if wet:
                rgb = (43, 112, 120)
            else:
                rgb = tuple(max(0, min(255, int(v))) for v in (43 + tone * 1.17, 70 + tone * .95, 57 + tone * .62))
            px[col, row] = rgb
            last = h
    big = img.resize((w * 2, w * 2), Image.NEAREST)
    draw = ImageDraw.Draw(big, "RGBA")
    step = max(1, (40 // SCALE) * 2)  # the original's 80 px grid at its 2 px per metre: one line per 40 m
    for k in range(0, w * 2, step):
        draw.line([(k, 0), (k, w * 2)], fill=(255, 237, 189, 38))
        draw.line([(0, k), (w * 2, k)], fill=(255, 237, 189, 38))
    out = TAIGA / "ui" / "atlas.png"
    out.parent.mkdir(parents=True, exist_ok=True)
    big.save(out, optimize=True)
    print(f"{out.relative_to(ROOT)}: {w * 2} px, {SCALE / 2:g} m per pixel")


if __name__ == "__main__":
    sys.exit(main())
