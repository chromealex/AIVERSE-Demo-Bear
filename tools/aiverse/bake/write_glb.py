# Writes the baked prototypes (bake.mjs output) as glTF binaries with the original textures as PBR materials.
# Shading follows forest.js fragment(): material per info.x id, ambient occlusion / tint from info.y / info.z.
import json, struct, sys, os, math
proto = json.load(open(sys.argv[1])); out = sys.argv[2]; os.makedirs(out, exist_ok=True)
TEX = 'textures/'
def mix(a, b, t): return [a[k] + (b[k] - a[k]) * t for k in range(3)]
def smooth(a, b, t):
    u = min(1, max(0, (t - a) / (b - a))); return u * u * (3 - 2 * u)
# material key -> (image, alpha, rough, factor)
MATS = {
    'bark':   ('bark.jpg', None, .92, [.86, 1.0, .96]),
    'birch':  ('bark.jpg', None, .9, [1.0, 1.0, .95]),
    'heart':  (None, None, .8, [.57, .376, .205]),
    'stone':  ('stone.jpg', None, .88, [.79, .81, .82]),
    'moss':   ('moss.jpg', None, .97, [.95, 1.0, .85]),
    'needles':('needles.png', .4, .8, [1, 1, 1]),
    'botany': ('botany.png', .37, .8, [1, 1, 1]),
    'grass':  (None, None, .9, [1, 1, 1]),
    'farbark': (None, None, .95, [1, 1, 1]),
    'fartwig': ('botany.png', .32, .85, [1, 1, 1]),
}
def classify(i):
    i = int(round(i))
    if i == 20: return 'farbark'
    if i == 21: return 'fartwig'
    if i in (0,): return 'bark'
    if i == 9: return 'birch'
    if i == 8: return 'heart'
    if i == 1: return 'stone'
    if i == 17: return 'moss'
    if i in (4, 5, 6, 7): return 'needles'
    if i >= 13: return 'botany'
    return 'grass'
def vertex(key, idn, p, n, uv, ao, extra, ax=1):
    """uv in glTF space and a linear vertex colour for one vertex."""
    u, v = uv
    if key in ('bark', 'birch'):
        moss = smooth(.39, 1., extra + .3)   # forest.js: velvet over the bark at the wet base (meta.z)
        c = mix([1, 1, 1], [.62, .74, .5], moss * .8)
        return [u, 1 - v * 1.0], [x * ao for x in c]
    if key == 'farbark':   # farForest(): flat bark colours, birch lighter
        return [u, 1 - v], [x * ao for x in mix([.17, .135, .108], [.45, .43, .365], extra)]
    if key == 'fartwig':   # farForest(): the botany atlas twig of the species
        return [.5 * extra + .007 + u * .486, 1 - (.5 + .007 + v * .486)], [min(1.5, (c * 1.6 + .022) * ao) for c in (.39, .58, .77)]
    if key == 'heart':
        return [u, 1 - v], [ao] * 3
    if key == 'stone':
        lichen = smooth(.19, 1.04, n[1] + .5) * .6
        c = mix([1, 1, 1], [.83 * 1.2, .88 * 1.25, .68 * 1.1], lichen)
        # forest.js projects the stone triplanar (scale .55); here per triangle: the plane of its dominant normal axis
        uvp = [(p[2], p[1]), (p[0], p[2]), (p[0], p[1])][ax]
        return [uvp[0] * .55 * .5, uvp[1] * .55 * .5], [x * ao for x in c]
    if key == 'moss':
        return [p[0] * .31 * .5, p[2] * .31 * .5], [ao * (.98 + .24 * v)] * 3
    if key == 'needles':
        ox, oy = (idn % 2) * .5, (.5 if idn < 5.5 else 0)
        tint = {4: [.74, .91, .89], 5: [.99, .88, .72]}.get(idn, [1, 1, 1])
        if idn == 6: tint = mix([.94, 1.04, .81], [2.07, .91, .37], smooth(.28, .92, extra))
        if idn == 7: tint = mix([.94, 1.08, .75], [1.25, 1.04, .74], extra)
        b = ao * (.96 + .32 * v) * 1.15
        return [ox + .002 + u * .496, 1 - (oy + .002 + v * .496)], [min(1.5, t * b) for t in tint]
    if key == 'botany':
        ox, oy = ((idn - 13) % 2) * .5, (.5 if idn < 15 else 0)
        tint = [.52, .77, .94] if idn < 15 else [1, 1, 1]
        if idn == 15: tint = mix([.59, .53, .42], [.99, .88, .57], extra)
        if idn == 16: tint = [.77, .86, .54]
        b = ao * (.71 + .38 * v) * (1.25 if idn < 15 else 1)
        return [ox + .006 + u * .488, 1 - (oy + .006 + v * .488)], [min(1.5, t * b) for t in tint]
    if idn == 10:   # leaf litter: a curled leaf with a raised midrib
        c = mix([.30, .145, .054], [.84, .515, .156], extra)
        return [u, v], [x * ao * (.87 + .16 * abs(u)) for x in c]
    # grass / bilberry leaves: flat colours of forest.js
    if idn == 12:
        c = mix([.132, .244, .092], [.46, .51, .182], smooth(0, .68, extra)); c = mix(c, [.67, .239, .062], smooth(.72, 1, extra))
        return [u, v], [x * ao * (.85 + .22 * v) for x in c]
    c = mix([.297, .363, .153], [.66, .492, .21], extra)
    return [u, v], [x * ao * (.82 + .61 * v) for x in c]
def srgb_to_lin(c): return [min(1, x) ** 2.2 for x in c]
def write(name, groups):
    prims = {}
    for g in groups:
        if not g or not g['idx']: continue
        P, N, UV, I, IDX = g['pos'], g['norm'], g['uv'], g['info'], g['idx']
        for t in range(0, len(IDX), 3):
            tri = IDX[t:t + 3]; idn = int(round(I[tri[0] * 3])); key = classify(idn)
            pr = prims.setdefault(key, {'v': {}, 'pos': [], 'nrm': [], 'uv': [], 'col': [], 'idx': []})
            ax = 1
            if key == 'stone':
                fn = [sum(N[v * 3 + c] for v in tri) for c in range(3)]
                ax = max(range(3), key=lambda c: abs(fn[c]))
            # three.js shades both sides with the vertex normal; the engine flips the normal on back faces, so every
            # triangle must face along its vertex normals
            a_, b_, c_ = ([P[v * 3 + q] for q in range(3)] for v in tri)
            e1 = [b_[q] - a_[q] for q in range(3)]; e2 = [c_[q] - a_[q] for q in range(3)]
            cr = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
            if sum(cr[q] * sum(N[v * 3 + q] for v in tri) for q in range(3)) < 0: tri = [tri[0], tri[2], tri[1]]
            for vi in tri:
                k = (id(g), vi, ax)
                if k not in pr['v']:
                    p = P[vi * 3:vi * 3 + 3]; n = N[vi * 3:vi * 3 + 3]
                    l = math.sqrt(sum(x * x for x in n)) or 1; n = [x / l for x in n]
                    uv, col = vertex(key, int(round(I[vi * 3])), p, n, UV[vi * 2:vi * 2 + 2], I[vi * 3 + 1], I[vi * 3 + 2], ax)
                    pr['v'][k] = len(pr['pos']); pr['pos'].append(p); pr['nrm'].append(n); pr['uv'].append(uv); pr['col'].append(srgb_to_lin(col) + [1])
                pr['idx'].append(pr['v'][k])
    bin_ = bytearray(); views = []; accs = []; meshes_prims = []; materials = []; images = []; textures = []; imgidx = {}
    def add(data, fmt, comps, target, typ, minmax=False):
        nonlocal bin_
        while len(bin_) % 4: bin_ += b'\0'
        off = len(bin_); flat = [x for row in data for x in row] if comps > 1 else data
        bin_ += struct.pack('<%d%s' % (len(flat), fmt), *flat)
        views.append({'buffer': 0, 'byteOffset': off, 'byteLength': len(bin_) - off, 'target': target})
        a = {'bufferView': len(views) - 1, 'componentType': 5126 if fmt == 'f' else 5125, 'count': len(data), 'type': typ}
        if minmax: a['min'] = [min(r[k] for r in data) for k in range(3)]; a['max'] = [max(r[k] for r in data) for k in range(3)]
        accs.append(a); return len(accs) - 1
    for key, pr in prims.items():
        img, cut, rough, fac = MATS[key]
        m = {'name': key, 'pbrMetallicRoughness': {'baseColorFactor': srgb_to_lin(fac) + [1], 'metallicFactor': 0, 'roughnessFactor': rough}}
        if img:
            if img not in imgidx:
                images.append({'uri': TEX + img}); textures.append({'source': len(images) - 1, 'sampler': 0}); imgidx[img] = len(textures) - 1
            m['pbrMetallicRoughness']['baseColorTexture'] = {'index': imgidx[img]}
        if cut is not None: m['alphaMode'] = 'MASK'; m['alphaCutoff'] = cut; m['doubleSided'] = True
        if key in ('grass', 'moss'): m['doubleSided'] = True
        materials.append(m)
        attrs = {'POSITION': add(pr['pos'], 'f', 3, 34962, 'VEC3', True), 'NORMAL': add(pr['nrm'], 'f', 3, 34962, 'VEC3'),
                 'TEXCOORD_0': add(pr['uv'], 'f', 2, 34962, 'VEC2'), 'COLOR_0': add(pr['col'], 'f', 4, 34962, 'VEC4')}
        meshes_prims.append({'attributes': attrs, 'indices': add(pr['idx'], 'I', 1, 34963, 'SCALAR'), 'material': len(materials) - 1})
    # one node name for every variant and LOD of a type: the engine retargets LOD models to models[0] by node name
    gl = {'asset': {'version': '2.0', 'generator': 'AIVERSE-Demo-Bear bake of forest.js (4f903fe)'}, 'scene': 0, 'scenes': [{'nodes': [0]}],
          'nodes': [{'name': 'Model', 'mesh': 0}], 'meshes': [{'primitives': meshes_prims}], 'materials': materials,
          'buffers': [{'byteLength': len(bin_)}], 'bufferViews': views, 'accessors': accs}
    if images: gl['images'] = images; gl['textures'] = textures; gl['samplers'] = [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}]
    js = json.dumps(gl, separators=(',', ':')).encode(); js += b' ' * (-len(js) % 4)
    while len(bin_) % 4: bin_ += b'\0'
    data = struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(bin_)) + struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(bin_), 0x004E4942) + bytes(bin_)
    open(os.path.join(out, name + '.glb'), 'wb').write(data)
    return len(data)
for name, p in proto.items():
    print(name, write(name, [p.get('wood'), p.get('foliage')] + ([p.get('ground')] if name.startswith('cover_') else [])))   # a tree's moss cushions are ground cover
