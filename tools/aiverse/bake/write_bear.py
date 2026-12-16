#!/usr/bin/env python3
"""Writes taiga/models/bear.glb from the bake of bear.js (bake_bear.mjs): the lofted skin, the guard hairs as
vertex-coloured cards and the face / claw solids, split over the rigid nodes of make_models.py (Body, Head, Jaw,
Leg*) so the pose clips (BEAR_POSES) and the view's animation graph keep working.
bear.js bind space (x forward) becomes model space facing +z: (x, y, z) -> (-z, y, x).
Usage: python3 write_bear.py <bear.json> <out.glb>
"""
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from make_models import Gltf, BEAR_POSES  # noqa: E402

src, out = sys.argv[1], sys.argv[2]
d = json.load(open(src))

def to_model(x, y, z): return [-z, y, x]

# bear.js joints: 0, 1 spine, 2 neck and head, 15 / 16 ears, 17 jaw; legs id .. id + 2 (3 front left, 6 back left,
# 9 front right, 12 back right: s = -1 is model +x, the make_models "L" side)
LEGS = {3: "LegFL", 6: "LegBL", 9: "LegFR", 12: "LegBR"}
def node_of(j):
    j = int(round(j))
    if j <= 1: return "Body"
    if j in (2, 15, 16): return "Head"
    if j == 17: return "Jaw"
    return LEGS[3 + (j - 3) // 3 * 3]

# pivots (model space): the head turns at the base of the neck, the jaw at its hinge, the legs at the hips
pivot = {"Body": [0, 0, 0], "Head": to_model(.62, .98, 0), "Jaw": to_model(.93, .745, 0)}
for leg in d["legs"]:
    pivot[LEGS[leg["id"]]] = to_model(*leg["hip"])

def dominant(j0, j1, w): return node_of(j1 if w > .5 else j0)

parts = {n: {} for n in pivot}   # node -> material -> [V, I]
def add(node, material, verts, tris):
    V, I = parts[node].setdefault(material, [[], []])
    base = len(V); px = pivot[node]
    for p, n, c in verts:
        V.append(([p[0] - px[0], p[1] - px[1], p[2] - px[2]], n, c))
    I += [base + i for i in tris]

def split(data, material, colour, per_tri_joint):
    """Distributes indexed triangles over the nodes by the dominant joint of their first vertex."""
    P, N, J, X = data["position"], data["normal"], data["joint"], data["index"]
    cmap = {}
    for t in range(0, len(X), 3):
        tri = X[t:t + 3]
        node = dominant(*J[3 * tri[0]:3 * tri[0] + 3])
        m = cmap.setdefault(node, {})
        out_idx = []
        for v in tri:
            if v not in m:
                p = to_model(*P[3 * v:3 * v + 3]); n = to_model(*N[3 * v:3 * v + 3])
                m[v] = len(m)
                verts.setdefault(node, []).append((p, n, colour(v)))
            out_idx.append(m[v])
        tris.setdefault(node, []).extend(out_idx)
    for node in verts:
        add(node, material, verts[node], tris[node])
    verts.clear(); tris.clear()

verts, tris = {}, {}
sk = d["skin"]
# bear.js wrote display colours; glTF COLOR_0 is linear. The skin shader multiplied the pigment by
# .18 + coat texture * (1.42, 1.94, 2.38): with the mean of coat.webp that is (.656, .615, .542).
lin = lambda c: min(1.0, max(0.0, c)) ** 2.2
COAT = (.656, .615, .542)
split(sk, "Skin", lambda v: [lin(c * COAT[k]) for k, c in enumerate(sk["pigment"][3 * v:3 * v + 3])], True)
fur = d["fur"]
split(fur, "Fur", lambda v: [lin(c) for c in fur["color"][3 * v:3 * v + 3]], True)

PART = {"head": "Head", "jaw": "Jaw"}
for s in d["solids"]:
    node = PART.get(s["part"]) or LEGS[int(s["part"][4:])]
    P, N = s["position"], s["normal"]
    vs = [(to_model(*P[i:i + 3]), to_model(*N[i:i + 3]), [c for c in s["color"]]) for i in range(0, len(P), 3)]
    add(node, "Solid%.2f" % s["rough"], vs, s["index"])

# glTF triangles of the swap (x, y, z) -> (-z, y, x) keep their winding (a rotation); front faces follow the normals
def material(name):
    rough = float(name[5:]) if name.startswith("Solid") else .92 if name == "Fur" else .8
    m = {"pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0, "roughnessFactor": rough}}
    if name == "Fur": m["doubleSided"] = True
    return m

g = Gltf()
root = g.node({"name": "Bear"})
def mesh(node):
    prims = []
    for mname, (V, I) in parts[node].items():
        prims.append({"attributes": {"POSITION": g.accessor([v[0] for v in V], 3, minmax=True),
                                     "NORMAL": g.accessor([v[1] for v in V], 3),
                                     "COLOR_0": g.accessor([v[2] for v in V], 3)},
                      "indices": g.accessor(I, 1, 5125, 34963), "material": g.material(mname, material(mname))})
    g.doc["meshes"].append({"name": node, "primitives": prims})
    return len(g.doc["meshes"]) - 1

body = g.node({"name": "Body", "mesh": mesh("Body")}, root)
head = g.node({"name": "Head", "translation": pivot["Head"], "mesh": mesh("Head")}, root)
jt = [pivot["Jaw"][k] - pivot["Head"][k] for k in range(3)]
# Jaw vertices were made relative to the jaw pivot; the node sits under the head
g.node({"name": "Jaw", "translation": jt, "mesh": mesh("Jaw")}, head)
for name in ("LegFL", "LegFR", "LegBL", "LegBR"):
    g.node({"name": name, "translation": pivot[name], "mesh": mesh(name)}, root)
g.poses(BEAR_POSES)
g.write(out)
n = sum(len(V) for p in parts.values() for V, _ in p.values())
print("bear.glb: %d vertices, %d fur strands of %d, %d bytes" % (n, d["kept"], d["strands"], os.path.getsize(out)))
