#!/usr/bin/env python3
"""Paw print atlas of the snow tracks (tracks.js at 4f903fe), baked from its fragment shader.

Writes taiga/ui/tracks/prints.png: six 128 px cells in a row, each 0.4 m x 0.4 m of ground, the print's forward
direction along +u (right) and its left side towards -v (up). Cells: 0 bear forepaw, 1 bear hind paw, 2 wolf,
3 deer hoof pair, 4 hare forepaw, 5 hare hind paw. The view script scripts/view/tracks.lua lays them on the ground.
The shader lit each print by the sun; the bake uses a fixed light from front-left (the view has no per-mark
lighting), keeps the grain of the velvet texture as value noise and the snow colours of tracks.js.
"""
import os
import numpy as np
from PIL import Image

CELL, SPAN = 128, 0.4
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def oval(px, pz, x, z, a, b):
    return (np.hypot((px - x) / a, (pz - z) / b) - 1.0) * min(a, b)


def imprint(px, pz, kind):
    pz = np.abs(pz)
    if kind < 1.5:
        d = oval(px, pz, -.028, 0, .068, .099) if kind < .5 else oval(px, pz, -.049, 0, .095, .079)
        d = np.minimum(d, oval(px, pz, .003, 0, .046, .089))
        for j in range(3):
            x = .102 - .009 * j * j
            d = np.minimum(d, oval(px, pz, x, .042 * j, .035, .0175))
            d = np.minimum(d, oval(px, pz, x + .054, .042 * j, .013, .005))
        return d
    if kind < 2.5:
        pad = oval(px, pz, -.028, .013, .034, .028)
        return np.minimum(pad, np.minimum(oval(px, pz, .038, .015, .025, .013), oval(px, pz, .014, .042, .022, .011)))
    if kind < 3.5:
        return (np.hypot(px / .069, (pz - (.026 - .16 * px)) / .018) - 1.0) * .018
    return oval(px, pz, 0, 0, .04, .028) if kind < 4.5 else oval(px, pz, 0, 0, .078, .033)


def noise(n, seed):
    rng = np.random.default_rng(seed)
    g = rng.random((n // 8 + 2, n // 8 + 2))
    img = Image.fromarray((g * 255).astype(np.uint8)).resize((n, n), Image.BICUBIC)
    return np.asarray(img, np.float32) / 255.0


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def cell(kind):
    s = (np.arange(CELL) + .5) / CELL * SPAN - SPAN / 2
    px, pz = np.meshgrid(s, s)          # u = forward (+x), v = side
    grain = noise(CELL, 7 + kind) * .55 - .28
    light = np.array([.8, -.6])         # paw space: from front-left
    d = imprint(px, pz, kind)
    slope = np.clip((imprint(px + .013 * light[0], pz + .013 * light[1], kind) - d) / .013, -1, 1)
    d = d + .018 * grain + .004
    edge = .006
    core = 1 - smooth(-edge, edge + .004, d)
    rim = 1 - smooth(0, edge + .016, np.abs(d - .007))
    wall = 1 - smooth(0, .034, np.abs(d + .011))
    shade = np.stack([.29, .375, .49])[None, None, :] - (wall * (.05 + .19 * slope))[..., None] + (.14 * grain)[..., None]
    snow = np.array([.94, .965, 1.0])[None, None, :]
    colour = snow * (1 - core[..., None]) + shade * core[..., None]
    glint = rim * (.15 + .18 * slope)
    alpha = .68 * core + np.maximum(0, glint) * (1 - core)
    rgba = np.concatenate([np.clip(colour, 0, 1), np.clip(alpha, 0, 1)[..., None]], axis=2)
    return (rgba * 255 + .5).astype(np.uint8)


def main():
    atlas = np.concatenate([cell(k) for k in range(6)], axis=1)
    out = os.path.join(ROOT, "taiga", "ui", "tracks", "prints.png")
    Image.fromarray(atlas, "RGBA").save(out, optimize=True)
    print(os.path.relpath(out, ROOT), atlas.shape[1], "x", atlas.shape[0])


if __name__ == "__main__":
    main()
