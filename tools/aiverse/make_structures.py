#!/usr/bin/env python3
"""Low-poly glTF models of the camp buildings and supply nodes (stage 4, CC0, generated, no external assets).

Writes taiga/models/{wall,roof,bed,store,hut,build_site,supply_logs,supply_branches,supply_grass}.glb with the glTF
writer of make_models.py. Sizes follow docs/building.js `types` (depth along the model's +z = the building's
forward axis, width along x, height up). Usage: python3 tools/aiverse/make_structures.py
"""
import math, os, sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(__file__))
from make_models import OUT, BARK, mat, ellipsoid, frustum, rotate_z, simple  # noqa: E402

GRASS = mat((0.62, 0.55, 0.28), 0.95)
BRANCH = mat((0.35, 0.27, 0.18), 0.95)
NEEDLES = mat((0.16, 0.3, 0.17), 0.9)
STAKE = mat((0.72, 0.6, 0.4), 0.8)


def log_x(x, y, z, length, r):
    """A log along x centred at (x, y, z)."""
    V, I = rotate_z(frustum((0, -length / 2, 0), r, r * 0.9, length, 8), 90)
    return [([p[0] + x, p[1] + y, p[2] + z], n, uv) for p, n, uv in V], I


def log_y(x, y, z, length, r):
    V, I = frustum((x, y, z), r, r * 0.85, length, 7)
    return V, I


def turn_y(part, deg):
    V, I = part; a = math.radians(deg); c, s = math.cos(a), math.sin(a)
    rot = lambda v: [v[0] * c + v[2] * s, v[1], -v[0] * s + v[2] * c]
    return [(rot(p), rot(n), uv) for p, n, uv in V], I


def tilt_x(part, deg, pivot_y=0.0):
    V, I = part; a = math.radians(deg); c, s = math.cos(a), math.sin(a)
    def rot(v, point):
        y = v[1] - (pivot_y if point else 0)
        out = [v[0], y * c - v[2] * s, y * s + v[2] * c]
        if point: out[1] += pivot_y
        return out
    return [(rot(p, True), rot(n, False), uv) for p, n, uv in V], I


def wall():  # Заслон: a fence of upright stakes with two rails, 2.66 m wide, 1.06 m high
    parts = [(log_y(x, 0, 0, 1.06 + 0.08 * math.sin(x * 7), 0.06), "Bark") for x in [i * 0.24 - 1.2 for i in range(11)]]
    parts += [(log_x(0, h, -0.08, 2.66, 0.05), "Bark") for h in (0.35, 0.8)]
    simple("wall", parts, {"Bark": BARK})


def roof():  # Навес: a lean-to of branches on two forked posts
    parts = [(log_y(x, 0, 0.7, 1.46, 0.07), "Bark") for x in (-1.2, 1.2)]
    parts.append((log_x(0, 1.46, 0.7, 2.7, 0.07), "Bark"))
    for i in range(9):
        x = i * 0.3 - 1.2
        parts.append((tilt_x(log_y(x, 0, 0, 1.75, 0.04), 52, 0), "Branch"))
    parts.append((tilt_x(ellipsoid((0, 0.85, -0.05), (1.35, 0.08, 0.95), 10, 4), 38, 0.85), "Needles"))
    simple("roof", parts, {"Bark": BARK, "Branch": BRANCH, "Needles": NEEDLES})


def bed():  # Лежанка: a low mound of dry grass
    simple("bed", [(ellipsoid((0, 0.04, 0), (0.92, 0.14, 0.64), 12, 5), "Grass"),
                   (ellipsoid((0.2, 0.1, 0.1), (0.5, 0.08, 0.35), 9, 4), "Grass")], {"Grass": GRASS})


def store():  # Тайник: a small log crib with a branch lid
    parts = []
    for k in range(4):
        y = 0.08 + k * 0.14
        parts += [(log_x(0, y, z, 1.4, 0.07), "Bark") for z in (-0.5, 0.5)]
        parts += [(turn_y(log_x(0, y + 0.07, x, 1.1, 0.07), 90), "Bark") for x in (-0.62, 0.62)]
    parts.append((ellipsoid((0, 0.66, 0), (0.8, 0.1, 0.62), 10, 4), "Needles"))
    simple("store", parts, {"Bark": BARK, "Needles": NEEDLES})


def hut():  # Стоянка: a conical shelter of poles covered with bark and needles
    parts = []
    for i in range(10):
        a = 2 * math.pi * i / 10
        part = tilt_x(log_y(0, 0, 0, 2.2, 0.05), 28, 0)
        parts.append((turn_y(part, math.degrees(a)), "Bark"))
    parts.append((frustum((0, 0, 0), 1.15, 0.12, 1.95, 12, caps=False), "Needles"))
    simple("hut", parts, {"Bark": BARK, "Needles": NEEDLES})


def site():  # a staked-out site: four stakes and a string of grass
    parts = [(log_y(x, 0, z, 0.55, 0.035), "Stake") for x in (-0.6, 0.6) for z in (-0.45, 0.45)]
    parts.append((ellipsoid((0, 0.02, 0), (0.7, 0.03, 0.55), 10, 3), "Grass"))
    simple("build_site", parts, {"Stake": STAKE, "Grass": GRASS})


def supplies():
    simple("supply_logs", [(log_x(0, 0.18, -0.2, 1.6, 0.16), "Bark"), (log_x(0.1, 0.18, 0.15, 1.4, 0.15), "Bark"),
                           (log_x(0, 0.44, 0, 1.5, 0.14), "Bark")], {"Bark": BARK})
    parts = []
    for i in range(7):
        parts.append((turn_y(tilt_x(log_y(0, 0, 0, 1.1, 0.025), 80, 0), i * 26 - 70), "Branch"))
    simple("supply_branches", parts, {"Branch": BRANCH})
    simple("supply_grass", [(frustum((x, 0, z), 0.16, 0.02, 0.55, 7), "Grass") for x, z in ((0, 0), (0.25, 0.1), (-0.2, 0.15), (0.05, -0.25))],
           {"Grass": GRASS})


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    wall(); roof(); bed(); store(); hut(); site(); supplies()
    for f in ("wall", "roof", "bed", "store", "hut", "build_site", "supply_logs", "supply_branches", "supply_grass"):
        print(f + ".glb", os.path.getsize(os.path.join(OUT, f + ".glb")))
