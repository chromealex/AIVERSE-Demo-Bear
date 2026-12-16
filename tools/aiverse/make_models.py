#!/usr/bin/env python3
"""Low-poly glTF models of the taiga for the AIVERSE version (CC0, generated, no external assets).

Writes taiga/models/*.glb: bear (legs and head as separate nodes for procedural animation), pines in three sizes,
birch, rock, boulder and log; wolf, deer and hare (stage 3) with the same Body / Head / Leg* nodes as the bear.
Stage 3 adds static pose clips (two equal keys) to the animals: the view's animationGraph (taiga/animation/*.json) adds
them on top of the bind pose with weights that scripts/view/taiga.lua computes from the native modules' view snapshots
(the curves of wildlife.js huntPose, bear.js swat / roar / scratch, family.js wolf pose). The glTF writer follows tools/models/gen_sample_models.py of the AIVERSE engine (MIT).
Usage: python3 tools/aiverse/make_models.py
"""
import json, math, os, struct

OUT = os.path.join(os.path.dirname(__file__), "..", "..", "taiga", "models")


def mat(rgb, rough=0.85, metal=0.0):
    return {"pbrMetallicRoughness": {"baseColorFactor": [*rgb, 1], "metallicFactor": metal, "roughnessFactor": rough}}


def fix_winding(V, I):
    out = []
    for t in range(0, len(I), 3):
        a, b, c = I[t:t + 3]
        pa, pb, pc = V[a][0], V[b][0], V[c][0]
        e1 = [pb[k] - pa[k] for k in range(3)]; e2 = [pc[k] - pa[k] for k in range(3)]
        cr = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
        n = [V[a][1][k] + V[b][1][k] + V[c][1][k] for k in range(3)]
        out += [a, b, c] if sum(cr[k] * n[k] for k in range(3)) >= 0 else [a, c, b]
    return V, out


def ellipsoid(center, radii, seg=12, rings=8):
    V, I = [], []
    for r in range(rings + 1):
        th = math.pi * r / rings
        for s in range(seg + 1):
            ph = 2 * math.pi * s / seg
            n = [math.sin(th) * math.cos(ph), math.cos(th), math.sin(th) * math.sin(ph)]
            p = [center[k] + n[k] * radii[k] for k in range(3)]
            nn = [n[k] / radii[k] for k in range(3)]; l = math.sqrt(sum(x * x for x in nn))
            V.append((p, [x / l for x in nn], [s / seg, r / rings]))
    for r in range(rings):
        for s in range(seg):
            a = r * (seg + 1) + s; b = a + seg + 1
            I += [a, b, a + 1, a + 1, b, b + 1]
    return fix_winding(V, I)


def frustum(base, r0, r1, h, seg=10, caps=True):
    """Truncated cone along +y from base (r1 = 0 gives a cone)."""
    V, I = [], []
    slope = (r0 - r1) / h
    for i in range(seg + 1):
        a = 2 * math.pi * i / seg; c, s = math.cos(a), math.sin(a)
        n = [c, slope, s]; l = math.sqrt(sum(x * x for x in n)); n = [x / l for x in n]
        V.append(([base[0] + c * r0, base[1], base[2] + s * r0], n, [i / seg, 1]))
        V.append(([base[0] + c * r1, base[1] + h, base[2] + s * r1], n, [i / seg, 0]))
    for i in range(seg):
        b = i * 2
        I += [b, b + 2, b + 1, b + 1, b + 2, b + 3]
    if caps:
        for y, r, ny in ((base[1], r0, -1), (base[1] + h, r1, 1)):
            if r <= 0: continue
            c0 = len(V); V.append(([base[0], y, base[2]], [0, ny, 0], [.5, .5]))
            for i in range(seg + 1):
                a = 2 * math.pi * i / seg
                V.append(([base[0] + math.cos(a) * r, y, base[2] + math.sin(a) * r], [0, ny, 0], [.5, .5]))
            for i in range(seg): I += [c0, c0 + 1 + i, c0 + 2 + i]
    return fix_winding(V, I)


def rotate_z(part, deg):
    """Lay a +y part along +x (logs)."""
    V, I = part; a = math.radians(deg); c, s = math.cos(a), math.sin(a)
    rot = lambda v: [v[0] * c - v[1] * s, v[0] * s + v[1] * c, v[2]]
    return [(rot(p), rot(n), uv) for p, n, uv in V], I


class Gltf:
    def __init__(self):
        self.doc = {"asset": {"version": "2.0", "generator": "AIVERSE-Demo-Bear make_models.py (CC0)"},
                    "scene": 0, "scenes": [{"nodes": []}], "nodes": [], "meshes": [], "materials": [],
                    "accessors": [], "bufferViews": [], "buffers": []}
        self.bin = bytearray()
        self.mats = {}

    def view(self, data, target):
        while len(self.bin) % 4: self.bin.append(0)
        v = {"buffer": 0, "byteOffset": len(self.bin), "byteLength": len(data)}
        if target is not None: v["target"] = target
        self.doc["bufferViews"].append(v)
        self.bin += data
        return len(self.doc["bufferViews"]) - 1

    def accessor(self, values, comps, ctype=5126, target=34962, minmax=False):
        flat = [x for v in values for x in (v if isinstance(v, (list, tuple)) else [v])]
        data = struct.pack("<%d%s" % (len(flat), {5126: "f", 5125: "I"}[ctype]), *flat)
        a = {"bufferView": self.view(data, target), "componentType": ctype, "count": len(values),
             "type": {1: "SCALAR", 2: "VEC2", 3: "VEC3", 4: "VEC4"}[comps]}
        if minmax:
            a["min"] = [min(v[k] for v in values) for k in range(comps)]
            a["max"] = [max(v[k] for v in values) for k in range(comps)]
        self.doc["accessors"].append(a)
        return len(self.doc["accessors"]) - 1

    def material(self, name, m):
        if name not in self.mats:
            self.doc["materials"].append(dict(m, name=name)); self.mats[name] = len(self.doc["materials"]) - 1
        return self.mats[name]

    def mesh(self, name, parts, materials):
        """parts: [((V, I), material name)], merged per material."""
        merged = {}
        for (V, I), m in parts:
            P = merged.setdefault(m, [[], []]); base = len(P[0]); P[0] += V; P[1] += [i + base for i in I]
        prims = []
        for m, (V, I) in merged.items():
            prims.append({"attributes": {"POSITION": self.accessor([v[0] for v in V], 3, minmax=True),
                                         "NORMAL": self.accessor([v[1] for v in V], 3),
                                         "TEXCOORD_0": self.accessor([v[2] for v in V], 2)},
                          "indices": self.accessor(I, 1, 5125, 34963), "material": self.material(m, materials[m])})
        self.doc["meshes"].append({"name": name, "primitives": prims})
        return len(self.doc["meshes"]) - 1

    def node(self, n, parent=None):
        self.doc["nodes"].append(n); i = len(self.doc["nodes"]) - 1
        if parent is None: self.doc["scenes"][0]["nodes"].append(i)
        else: self.doc["nodes"][parent].setdefault("children", []).append(i)
        return i

    def poses(self, poses):
        """Static pose clips: {clip: {node name: {"rx"/"ry"/"rz": degrees, "t": [dx, dy, dz] metres}}}. Rotations
        compose X, then Y, then Z in the node's frame; translations are offsets from the bind translation."""
        index = {n.get("name"): i for i, n in enumerate(self.doc["nodes"])}
        def quat(axis, deg):
            h = math.radians(deg) / 2
            q = [0.0, 0.0, 0.0, math.cos(h)]; q["xyz".index(axis)] = math.sin(h)
            return q
        def mul(a, b):
            ax, ay, az, aw = a; bx, by, bz, bw = b
            return [aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
                    aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz]
        anims = self.doc.setdefault("animations", [])
        for clip, nodes in poses.items():
            samplers, channels = [], []
            for name, pose in nodes.items():
                node = index[name]
                if any(k in pose for k in ("rx", "ry", "rz")):
                    q = [0.0, 0.0, 0.0, 1.0]
                    for axis in "xyz":
                        if "r" + axis in pose: q = mul(q, quat(axis, pose["r" + axis]))
                    samplers.append((node, "rotation", q))
                if "t" in pose:
                    base = self.doc["nodes"][node].get("translation", [0, 0, 0])
                    samplers.append((node, "translation", [base[k] + pose["t"][k] for k in range(3)]))
            out = []
            for node, path, value in samplers:
                times = self.accessor([0.0, 1.0], 1, target=None)
                self.doc["accessors"][times]["min"] = [0.0]; self.doc["accessors"][times]["max"] = [1.0]
                out.append({"input": times, "output": self.accessor([value, value], len(value), target=None), "interpolation": "STEP"})
                channels.append({"sampler": len(out) - 1, "target": {"node": node, "path": path}})
            anims.append({"name": clip, "samplers": out, "channels": channels})

    def write(self, path):
        while len(self.bin) % 4: self.bin.append(0)
        self.doc["buffers"] = [{"byteLength": len(self.bin)}]
        js = json.dumps(self.doc, separators=(",", ":")).encode()
        while len(js) % 4: js += b" "
        with open(path, "wb") as f:
            f.write(struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(js) + 8 + len(self.bin)))
            f.write(struct.pack("<I4s", len(js), b"JSON")); f.write(js)
            f.write(struct.pack("<I4s", len(self.bin), b"BIN\0")); f.write(self.bin)


def simple(name, parts, materials):
    g = Gltf(); g.node({"name": name, "mesh": g.mesh(name, parts, materials)}); g.write(os.path.join(OUT, name + ".glb"))


FUR = {"Fur": mat((0.30, 0.19, 0.11), 0.95), "Muzzle": mat((0.52, 0.38, 0.25), 0.9), "Nose": mat((0.05, 0.04, 0.04), 0.4)}


# Pose clips (rx > 0 lowers the nose / swings a leg back; ry > 0 turns towards model +x).
front, back = ("LegFL", "LegFR"), ("LegBL", "LegBR")
BEAR_POSES = {
    "Bite": {"Head": {"rx": 38, "t": [0, -0.12, 0.08]}, "Body": {"rx": 5}},            # muzzle down to the catch
    "JawOpen": {"Jaw": {"rx": 32}},
    "Load": {"Body": {"t": [0, -0.1, -0.05]}, "Head": {"rx": 12}, **{l: {"rx": 8} for l in front}, **{l: {"rx": -10} for l in back}},
    "Reach": {"Head": {"t": [0, -0.05, 0.1]}, "Body": {"rx": 4}, **{l: {"rx": -45} for l in front}},
    "Brace": {"Body": {"t": [0, -0.05, 0]}, **{l: {"rx": -20} for l in front}},
    "ShakeL": {"Head": {"rz": 22}}, "ShakeR": {"Head": {"rz": -22}},
    "SwatUpL": {"LegFL": {"rx": -115, "rz": -15}, "Body": {"rz": 6}, "Head": {"ry": 10}},
    "SwatUpR": {"LegFR": {"rx": -115, "rz": 15}, "Body": {"rz": -6}, "Head": {"ry": -10}},
    "SwatHitL": {"LegFL": {"rx": -55, "rz": 25}, "Body": {"rz": -4}},
    "SwatHitR": {"LegFR": {"rx": -55, "rz": -25}, "Body": {"rz": 4}},
    "Roar": {"Head": {"rx": -32, "t": [0, 0.08, 0.04]}, "Body": {"t": [0, 0.04, 0]}},
    "RearUp": {"Body": {"rx": -12, "t": [0, 0.1, 0]}, "Head": {"rx": -10}, **{l: {"rx": -60} for l in front}},
    "ScratchL": {"LegFL": {"rx": -40}}, "ScratchR": {"LegFR": {"rx": -40}},
    "NoseDown": {"Head": {"rx": 28, "t": [0, -0.08, 0.02]}},
    "LookPos": {"Head": {"ry": 33}}, "LookNeg": {"Head": {"ry": -33}},
    "Climb": {**{l: {"rx": -70} for l in front}, **{l: {"rx": -20} for l in back}, "Head": {"rx": 25}},
}


def bear():
    """Brown bear, about 1.15 m at the shoulder and 2 m long, facing +z. Nodes: Body, Head, Leg* (pivots at the hips)."""
    g = Gltf()
    root = g.node({"name": "Bear"})
    body = g.node({"name": "Body", "mesh": g.mesh("Body", [
        (ellipsoid((0, 0.95, -0.05), (0.52, 0.5, 0.92)), "Fur"),
        (ellipsoid((0, 1.17, 0.42), (0.46, 0.34, 0.42)), "Fur"),              # shoulder hump
        (ellipsoid((0, 0.98, -0.86), (0.18, 0.16, 0.14)), "Fur")], FUR)}, root)  # tail
    head = g.node({"name": "Head", "translation": [0, 1.12, 0.86], "mesh": g.mesh("Head", [
        (ellipsoid((0, 0.02, 0.12), (0.3, 0.27, 0.32)), "Fur"),
        (ellipsoid((0, -0.06, 0.42), (0.15, 0.13, 0.18)), "Muzzle"),
        (ellipsoid((0, -0.03, 0.58), (0.06, 0.05, 0.04)), "Nose"),
        (ellipsoid((0.19, 0.25, 0.02), (0.08, 0.09, 0.05)), "Fur"),
        (ellipsoid((-0.19, 0.25, 0.02), (0.08, 0.09, 0.05)), "Fur")], FUR)}, root)
    # Lower jaw hinged under the muzzle (bear.js bone 17: opens for the bite and the roar).
    g.node({"name": "Jaw", "translation": [0, -0.12, 0.3], "mesh": g.mesh("Jaw", [
        (ellipsoid((0, -0.02, 0.12), (0.11, 0.05, 0.15)), "Muzzle")], FUR)}, head)
    for name, x, z in (("LegFL", 0.27, 0.48), ("LegFR", -0.27, 0.48), ("LegBL", 0.27, -0.55), ("LegBR", -0.27, -0.55)):
        g.node({"name": name, "translation": [x, 0.78, z], "mesh": g.mesh(name, [
            (frustum((0, -0.74, 0), 0.15, 0.18, 0.74, 10), "Fur"),
            (ellipsoid((0, -0.74, 0.06), (0.15, 0.07, 0.2)), "Muzzle")], FUR)}, root)
    g.poses(BEAR_POSES)
    g.write(os.path.join(OUT, "bear.glb"))


def quadruped(name, coat, body, head, legs, extra=(), head_parts=(), poses=None):
    """Four-legged animal facing +z: Body (ellipsoids), Head node at `head` (parts in head space), Leg* pivots at the hips.
    legs = (x, hip_y, z_front, z_back, r_top, r_bottom)."""
    g = Gltf()
    root = g.node({"name": name.capitalize()})
    g.node({"name": "Body", "mesh": g.mesh("Body", [(ellipsoid(c, r), m) for c, r, m in body] + list(extra), coat)}, root)
    g.node({"name": "Head", "translation": list(head), "mesh": g.mesh("Head", [(ellipsoid(c, r), m) for c, r, m in head_parts], coat)}, root)
    x, hip, zf, zb, r0, r1 = legs
    for leg, lx, lz in (("LegFL", x, zf), ("LegFR", -x, zf), ("LegBL", x, zb), ("LegBR", -x, zb)):
        g.node({"name": leg, "translation": [lx, hip, lz], "mesh": g.mesh(leg, [(frustum((0, -hip, 0), r1, r0, hip, 8), "Coat")], coat)}, root)
    if poses: g.poses(poses)
    g.write(os.path.join(OUT, name + ".glb"))


FRONT, BACK = ("LegFL", "LegFR"), ("LegBL", "LegBR")
# Prey (wildlife.js advanceHunt): legs fold as it falls, kick while it is grabbed, head drops and turns.
PREY_POSES = {
    "Fold": {**{l: {"rx": -39} for l in FRONT}, **{l: {"rx": 44} for l in BACK}},
    "KickPos": {"LegFL": {"rx": -40}, "LegFR": {"rx": -40}, "LegBL": {"rx": 40}, "LegBR": {"rx": 40}},
    "KickNeg": {"LegFL": {"rx": 40}, "LegFR": {"rx": 40}, "LegBL": {"rx": -40}, "LegBR": {"rx": -40}},
    "HeadDown": {"Head": {"rx": 28}},
    "HeadPos": {"Head": {"ry": 14}}, "HeadNeg": {"Head": {"ry": -14}},
}
# Wolf (family.js pose): crouch tucks the legs and lowers the head, the leap stretches them, a swat jerks the head.
WOLF_POSES = {
    "Crouch": {"Body": {"t": [0, -0.06, 0]}, "Head": {"rx": 14}, **{l: {"rx": 24} for l in FRONT}, **{l: {"rx": -24} for l in BACK}},
    "Leap": {"Head": {"rx": -13}, **{l: {"rx": -53} for l in FRONT}, **{l: {"rx": 53} for l in BACK}},
    "ShockPos": {"Head": {"ry": 30, "rx": -22}}, "ShockNeg": {"Head": {"ry": -30, "rx": -22}},
}


def wolf():
    """Grey wolf, about 0.8 m at the shoulder (fauna.js 'wolf' colours)."""
    coat = {"Coat": mat((0.51, 0.47, 0.40), 0.95), "Dark": mat((0.19, 0.18, 0.17), 0.9), "Cream": mat((0.85, 0.80, 0.69), 0.9),
            "Nose": mat((0.05, 0.04, 0.04), 0.4)}
    quadruped("wolf", coat,
              [((0, 0.72, 0), (0.2, 0.22, 0.52), "Coat"), ((0, 0.8, 0.28), (0.22, 0.24, 0.3), "Coat"),
               ((0, 0.62, 0.05), (0.15, 0.12, 0.4), "Cream"), ((0, 0.72, -0.62), (0.07, 0.07, 0.28), "Dark")],
              (0, 0.9, 0.62), (0.14, 0.64, 0.3, -0.36, 0.06, 0.04),
              head_parts=[((0, 0, 0), (0.15, 0.14, 0.17), "Coat"), ((0, -0.04, 0.2), (0.07, 0.06, 0.14), "Cream"),
                          ((0, -0.02, 0.34), (0.03, 0.03, 0.025), "Nose"), ((0.08, 0.15, -0.03), (0.035, 0.08, 0.025), "Dark"),
                          ((-0.08, 0.15, -0.03), (0.035, 0.08, 0.025), "Dark")], poses=WOLF_POSES)


def deer():
    """Siberian roe/red deer, about 1.1 m at the shoulder (fauna.js 'deer' colours)."""
    coat = {"Coat": mat((0.58, 0.38, 0.24), 0.9), "Dark": mat((0.29, 0.18, 0.12), 0.9), "Cream": mat((0.83, 0.71, 0.57), 0.9),
            "Antler": mat((0.62, 0.55, 0.45), 0.8), "Nose": mat((0.05, 0.04, 0.04), 0.4)}
    quadruped("deer", coat,
              [((0, 1.05, 0), (0.22, 0.26, 0.6), "Coat"), ((0, 0.95, 0.02), (0.16, 0.15, 0.48), "Cream"),
               ((0, 1.1, -0.62), (0.08, 0.08, 0.06), "Cream"), ((0, 1.3, 0.48), (0.1, 0.32, 0.12), "Coat")],
              (0, 1.62, 0.64), (0.13, 0.9, 0.42, -0.46, 0.06, 0.03),
              head_parts=[((0, 0, 0), (0.1, 0.11, 0.17), "Coat"), ((0, -0.04, 0.17), (0.06, 0.06, 0.08), "Dark"),
                          ((0, -0.03, 0.25), (0.03, 0.025, 0.02), "Nose"), ((0.09, 0.1, -0.06), (0.05, 0.08, 0.02), "Coat"),
                          ((-0.09, 0.1, -0.06), (0.05, 0.08, 0.02), "Coat"),
                          ((0.06, 0.3, -0.04), (0.025, 0.22, 0.025), "Antler"), ((-0.06, 0.3, -0.04), (0.025, 0.22, 0.025), "Antler")],
              poses=PREY_POSES)


def hare():
    """Mountain hare, about 0.3 m tall (fauna.js 'hare' colours)."""
    coat = {"Coat": mat((0.53, 0.44, 0.33), 0.95), "Cream": mat((0.85, 0.8, 0.69), 0.9), "Dark": mat((0.24, 0.19, 0.16), 0.9)}
    quadruped("hare", coat,
              [((0, 0.24, -0.02), (0.11, 0.13, 0.2), "Coat"), ((0, 0.2, 0.02), (0.08, 0.08, 0.15), "Cream"),
               ((0, 0.27, -0.21), (0.05, 0.05, 0.04), "Cream")],
              (0, 0.36, 0.16), (0.07, 0.2, 0.1, -0.12, 0.035, 0.025),
              head_parts=[((0, 0, 0), (0.07, 0.07, 0.08), "Coat"), ((0.03, 0.14, -0.03), (0.018, 0.1, 0.03), "Coat"),
                          ((-0.03, 0.14, -0.03), (0.018, 0.1, 0.03), "Coat"), ((0.03, 0.22, -0.03), (0.016, 0.03, 0.025), "Dark"),
                          ((-0.03, 0.22, -0.03), (0.016, 0.03, 0.025), "Dark")], poses=PREY_POSES)


BARK = mat((0.29, 0.21, 0.15), 0.95)
NEEDLES = mat((0.12, 0.25, 0.14), 0.9)


def pine(name, height, radius, tiers):
    trunk = frustum((0, 0, 0), radius, radius * 0.35, height, 8)
    parts = [(trunk, "Bark")]
    bottom = height * 0.4
    for t in range(tiers):
        f = t / tiers
        y = bottom + (height - bottom) * f * 0.92
        r = (1 - f) * height * 0.2 + 0.35
        parts.append((frustum((0, y, 0), r, 0.0, (height - bottom) / tiers * 1.7, 9), "Needles"))
    simple(name, parts, {"Bark": BARK, "Needles": NEEDLES})


def birch():
    parts = [(frustum((0, 0, 0), 0.13, 0.06, 13, 8), "Bark")]
    for (x, y, z, r) in ((0, 9.5, 0, 2.2), (0.8, 8.0, 0.5, 1.6), (-0.7, 10.8, -0.4, 1.5), (0.2, 12, 0.3, 1.2)):
        parts.append((ellipsoid((x, y, z), (r, r * 1.2, r), 9, 6), "Leaves"))
    simple("birch", parts, {"Bark": mat((0.86, 0.84, 0.78), 0.8), "Leaves": mat((0.36, 0.52, 0.2), 0.85)})


def rocks():
    stone = {"Stone": mat((0.47, 0.47, 0.45), 0.9), "Moss": mat((0.29, 0.36, 0.17), 0.95)}
    simple("rock", [(ellipsoid((0, 0.15, 0), (0.55, 0.42, 0.48), 8, 5), "Stone"),
                    (ellipsoid((0.05, 0.42, 0), (0.36, 0.12, 0.32), 8, 4), "Moss")], stone)
    simple("boulder", [(ellipsoid((0, 0.4, 0), (1.3, 1.05, 1.15), 10, 6), "Stone"),
                       (ellipsoid((0.3, 0.1, 0.6), (0.7, 0.55, 0.6), 8, 5), "Stone"),
                       (ellipsoid((0, 1.2, 0), (0.85, 0.25, 0.75), 9, 4), "Moss")], stone)
    simple("log", [(rotate_z(frustum((0, -1.6, 0), 0.26, 0.22, 3.2, 9), 90), "Bark")], {"Bark": BARK})


def salmon():
    """Stage 2: a salmon (body along +z, head at +z), tail as its own node for the swim wiggle."""
    scales = {"Back": mat((0.18, 0.26, 0.25), 0.35, 0.15), "Belly": mat((0.93, 0.6, 0.45), 0.4, 0.1),
              "Fin": mat((0.47, 0.24, 0.18), 0.7)}
    simple("salmon", [(ellipsoid((0, 0.02, 0.02), (0.07, 0.08, 0.3), 10, 6), "Back"),
                      (ellipsoid((0, -0.025, 0.04), (0.06, 0.05, 0.24), 10, 5), "Belly"),
                      (ellipsoid((0, -0.01, -0.32), (0.015, 0.075, 0.07), 6, 4), "Fin"),
                      (ellipsoid((0, 0.1, -0.02), (0.01, 0.04, 0.06), 5, 3), "Fin")], scales)


def den():
    """Stage 2: the den mound, a heap of dug earth with a dark entrance facing +z and a grass lining."""
    earth = {"Earth": mat((0.33, 0.25, 0.17), 0.95), "Hole": mat((0.05, 0.04, 0.03), 1.0),
             "Grass": mat((0.62, 0.55, 0.3), 0.9)}
    simple("den", [(ellipsoid((0, 0.1, -0.2), (1.35, 0.7, 1.2), 12, 6), "Earth"),
                   (ellipsoid((0.9, 0.0, 0.6), (0.45, 0.3, 0.4), 8, 4), "Earth"),
                   (ellipsoid((0, 0.32, 0.72), (0.5, 0.42, 0.32), 10, 5), "Hole"),
                   (ellipsoid((0, 0.04, 1.15), (0.55, 0.06, 0.35), 8, 3), "Grass")], earth)


def stump():   # a thin trunk broken at world.js splitHeight (0.70 m)
    simple("stump", [(frustum((0, 0, 0), 0.2, 0.17, 0.7, 9), "Bark"),
                     (frustum((0, 0.7, 0), 0.17, 0.05, 0.12, 9, caps=True), "Wood")],
           {"Bark": BARK, "Wood": mat((0.72, 0.6, 0.42), 0.9)})


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    # bear.glb comes from the bake of the three.js bear (tools/aiverse/bake/bake.sh, write_bear.py); bear() is the
    # primitive stand-in it replaced
    pine("pine_young", 7, 0.14, 4)
    pine("pine", 14, 0.24, 6)
    pine("pine_tall", 22, 0.36, 8)
    birch()
    rocks()
    salmon()
    den()
    stump()
    wolf()
    deer()
    hare()
    for f in sorted(os.listdir(OUT)): print(f, os.path.getsize(os.path.join(OUT, f)))
