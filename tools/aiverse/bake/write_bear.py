#!/usr/bin/env python3
"""Writes taiga/models/bear.glb from the bake of bear.js (bake_bear.mjs): a skinned bear on the bones of bear.js.

- Skin, guard-hair cards and face / claw solids in one skinned mesh; weights are bear.js's own (two joints per
  vertex), the solids follow their joint (face: head, lower lip: jaw, claws: foot).
- Skeleton: Body (bear.js bone 0, pelvis) -> Chest (1) -> Head (2) -> Jaw (17), Ear*; the forelegs hang from the
  chest, the hind legs from the pelvis: Leg?? (upper) -> Leg??_knee -> Leg??_foot. Joints sit at bear.js's pivots.
- Clips: Idle / Walk / Run = bear.js solve() on flat ground over one phase cycle (1 s; the view plays them at
  speed / stride), plus the static pose clips of make_models.BEAR_POSES on the same names (Body, Head, Jaw, Leg??).
bear.js bind space (x forward) becomes model space facing +z: (x, y, z) -> (-z, y, x).
Usage: python3 write_bear.py <bear.json> <out.glb>
"""
import json, math, os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from make_models import Gltf, BEAR_POSES  # noqa: E402

src, out = sys.argv[1], sys.argv[2]
d = json.load(open(src))

def to_model(x, y, z): return [-z, y, x]

# bear.js bone -> (name, parent bone); legs: s = -1 is model +x, the make_models "L" side
LEG = {3: "LegFL", 6: "LegBL", 9: "LegFR", 12: "LegBR"}
bones = {0: ("Body", None), 1: ("Chest", 0), 2: ("Head", 1), 17: ("Jaw", 2), 15: ("EarL", 2), 16: ("EarR", 2)}
for i, name in LEG.items():
    bones[i] = (name, 1 if i in (3, 9) else 0)
    bones[i + 1] = (name + "_knee", i)
    bones[i + 2] = (name + "_foot", i + 1)
order = [0, 1, 2, 17, 15, 16, 3, 4, 5, 9, 10, 11, 6, 7, 8, 12, 13, 14]
slot = {b: k for k, b in enumerate(order)}
rest = {int(k): to_model(*v) for k, v in d["rest"].items()}

def mat_from_three(e): return [[e[c * 4 + r] for c in range(4)] for r in range(4)]   # three.js: column-major
R = [[0, 0, -1, 0], [0, 1, 0, 0], [1, 0, 0, 0], [0, 0, 0, 1]]
RT = [[R[c][r] for c in range(4)] for r in range(4)]
def mul(a, b): return [[sum(a[r][k] * b[k][c] for k in range(4)) for c in range(4)] for r in range(4)]
def trans(t): return [[1, 0, 0, t[0]], [0, 1, 0, t[1]], [0, 0, 1, t[2]], [0, 0, 0, 1]]
def inverse(m):   # rotation x uniform scale + translation
    s2 = sum(m[r][0] ** 2 for r in range(3))
    rt = [[m[c][r] / s2 for c in range(3)] for r in range(3)]
    t = [-sum(rt[r][k] * m[k][3] for k in range(3)) for r in range(3)]
    return [rt[0] + [t[0]], rt[1] + [t[1]], rt[2] + [t[2]], [0, 0, 0, 1]]
def decompose(m):
    s = math.sqrt(sum(m[r][0] ** 2 for r in range(3)))
    r = [[m[i][j] / s for j in range(3)] for i in range(3)]
    tr = r[0][0] + r[1][1] + r[2][2]
    if tr > 0:
        q = math.sqrt(tr + 1) * 2; w = q / 4; x = (r[2][1] - r[1][2]) / q; y = (r[0][2] - r[2][0]) / q; z = (r[1][0] - r[0][1]) / q
    elif r[0][0] > r[1][1] and r[0][0] > r[2][2]:
        q = math.sqrt(1 + r[0][0] - r[1][1] - r[2][2]) * 2; w = (r[2][1] - r[1][2]) / q; x = q / 4; y = (r[0][1] + r[1][0]) / q; z = (r[0][2] + r[2][0]) / q
    elif r[1][1] > r[2][2]:
        q = math.sqrt(1 + r[1][1] - r[0][0] - r[2][2]) * 2; w = (r[0][2] - r[2][0]) / q; x = (r[0][1] + r[1][0]) / q; y = q / 4; z = (r[1][2] + r[2][1]) / q
    else:
        q = math.sqrt(1 + r[2][2] - r[0][0] - r[1][1]) * 2; w = (r[1][0] - r[0][1]) / q; x = (r[0][2] + r[2][0]) / q; y = (r[1][2] + r[2][1]) / q; z = q / 4
    n = math.sqrt(x * x + y * y + z * z + w * w)
    return [m[0][3], m[1][3], m[2][3]], [x / n, y / n, z / n, w / n], [s, s, s]

def local_pose(frame):
    """Joint local TRS of one frame of bear.js bone matrices (bind space -> posed), in model space."""
    world = {b: mul(mul(mul(R, mat_from_three(frame[b])), RT), trans(rest[b])) for b in order}
    return {b: decompose(world[b] if bones[b][1] is None else mul(inverse(world[bones[b][1]]), world[b])) for b in order}

lin = lambda c: min(1.0, max(0.0, c)) ** 2.2
COAT = (.656, .615, .542)   # the skin shader's .18 + coat texture * (1.42, 1.94, 2.38) at the mean of coat.webp

prims = {}   # material -> [positions, normals, colours, joints, weights, indices]
def prim(material): return prims.setdefault(material, [[], [], [], [], [], []])
def weights(j0, j1, w):
    j0, j1 = slot[int(round(j0))], slot[int(round(j1))]
    if j0 == j1 or w <= 0: return [j0, 0, 0, 0], [1, 0, 0, 0]
    if w >= 1: return [j1, 0, 0, 0], [1, 0, 0, 0]
    return [j0, j1, 0, 0], [1 - w, w, 0, 0]

def indexed(data, material, colour):
    P, N, J, X = data["position"], data["normal"], data["joint"], data["index"]
    pr = prim(material); base = len(pr[0])
    for v in range(len(P) // 3):
        pr[0].append(to_model(*P[3 * v:3 * v + 3])); pr[1].append(to_model(*N[3 * v:3 * v + 3]))
        pr[2].append(colour(v)); jj, ww = weights(*J[3 * v:3 * v + 3]); pr[3].append(jj); pr[4].append(ww)
    pr[5] += [base + i for i in X]

sk, fur = d["skin"], d["fur"]
indexed(sk, "Skin", lambda v: [lin(c * COAT[k]) for k, c in enumerate(sk["pigment"][3 * v:3 * v + 3])])
indexed(fur, "Fur", lambda v: [lin(c) for c in fur["color"][3 * v:3 * v + 3]])
PART = {"head": 2, "jaw": 17}
for s in d["solids"]:
    b = PART[s["part"]] if s["part"] in PART else int(s["part"][4:]) + 2
    P, N = s["position"], s["normal"]
    pr = prim("Solid%.2f" % s["rough"]); base = len(pr[0])
    for i in range(0, len(P), 3):
        pr[0].append(to_model(*P[i:i + 3])); pr[1].append(to_model(*N[i:i + 3])); pr[2].append(list(s["color"]))
        pr[3].append([slot[b], 0, 0, 0]); pr[4].append([1, 0, 0, 0])
    pr[5] += [base + i for i in s["index"]]

def material(name):
    rough = float(name[5:]) if name.startswith("Solid") else .92 if name == "Fur" else .8
    m = {"pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0, "roughnessFactor": rough}}
    if name == "Fur": m["doubleSided"] = True
    return m

g = Gltf()
def raw(fmt, comps, ctype, values, target):
    data = struct.pack("<%d%s" % (comps * len(values), fmt), *[x for v in values for x in v])
    g.doc["accessors"].append({"bufferView": g.view(data, target), "componentType": ctype, "count": len(values),
                               "type": {4: "VEC4", 16: "MAT4"}[comps]})
    return len(g.doc["accessors"]) - 1

root = g.node({"name": "Bear"})
nodes = {}
for b in order:
    name, parent = bones[b]
    t = rest[b] if parent is None else [rest[b][k] - rest[parent][k] for k in range(3)]
    nodes[b] = g.node({"name": name, "translation": t}, root if parent is None else nodes[parent])
ibm = [[1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -rest[b][0], -rest[b][1], -rest[b][2], 1] for b in order]   # column-major
g.doc["skins"] = [{"joints": [nodes[b] for b in order], "skeleton": nodes[0], "inverseBindMatrices": raw("f", 16, 5126, ibm, None)}]

primitives = []
for name, (P, N, C, J, W, I) in prims.items():
    primitives.append({"attributes": {"POSITION": g.accessor(P, 3, minmax=True), "NORMAL": g.accessor(N, 3),
                                      "COLOR_0": g.accessor(C, 3), "JOINTS_0": raw("H", 4, 5123, J, 34962),
                                      "WEIGHTS_0": g.accessor(W, 4)},
                       "indices": g.accessor(I, 1, 5125, 34963), "material": g.material(name, material(name))})
g.doc["meshes"].append({"name": "Bear", "primitives": primitives})
g.node({"name": "BearMesh", "mesh": len(g.doc["meshes"]) - 1, "skin": 0}, root)

# gait clips: one phase cycle in 1 s, the first key repeated at the end so the loop closes
anims = g.doc.setdefault("animations", [])
for clip, frames in d["anims"].items():
    n = len(frames)
    poses = [local_pose(f) for f in frames]
    poses.append(poses[0])
    times = [k / n for k in range(len(poses))] if n > 1 else [0.0, 1.0]
    tacc = g.accessor(times, 1, target=None)
    g.doc["accessors"][tacc]["min"] = [times[0]]; g.doc["accessors"][tacc]["max"] = [times[-1]]
    samplers, channels = [], []
    for b in order:
        for k, path in enumerate(("translation", "rotation", "scale")):
            values = [p[b][k] for p in poses]
            samplers.append({"input": tacc, "output": g.accessor(values, len(values[0]), target=None), "interpolation": "LINEAR"})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": nodes[b], "path": path}})
    anims.append({"name": clip, "samplers": samplers, "channels": channels})
g.poses(BEAR_POSES)
g.write(out)
nv = sum(len(p[0]) for p in prims.values())
print("bear.glb: %d vertices, %d joints, clips %s, %d fur strands of %d, %d bytes"
      % (nv, len(order), ", ".join(d["anims"]), d["kept"], d["strands"], os.path.getsize(out)))
