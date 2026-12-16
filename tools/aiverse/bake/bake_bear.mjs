// Bakes the bear of the original three.js version (bear.js at 4f903fe) into raw data for write_bear.py: the lofted
// skin (positions, normals, joints, pigment, coat UV), the guard hairs as static ribbons in the bind pose, and the
// solid face / claw parts. Coordinates stay in bear.js bind space (x forward, y up, metres).
// Usage (from bake.sh): node bake_bear.mjs <three.js src dir> <out.json>
globalThis.matchMedia = () => ({matches: false}); globalThis.self = globalThis;
const SRC = new URL(process.argv[2].replace(/\/?$/, '/'), 'file://').href.replace(/\/$/, ''), OUT = process.argv[3];
const T = await import(SRC + '/three.module.min.js');
const B = await import(SRC + '/bear.js');
const fs = await import('fs');

B.torso(); B.face();
for (const s of [-1, 1]) { B.leg(true, s); B.leg(false, s); }

const r = x => Math.round(x * 1e5) / 1e5;
const skin = {position: B.bodyData.position.map(r), normal: B.bodyData.normal.map(r), joint: B.bodyData.joint.map(r),
              pigment: B.bodyData.pigment.map(r), groom: B.bodyData.groom.map(r), index: B.elements.slice()};

// Guard hairs: the vertex shader's strand at rest (no wind, dry): p(u) = root + u d + u (u - 1) bend + z frizz,
// widened across the hair normal (a view-independent card in the coat plane). Every `keep`-th strand, wider.
const F = B.furData, count = F.thickness.length, keep = Number(process.env.BEAR_FUR_KEEP || 4);
const ribbon = [[-1, 0, 0], [1, 0, 0], [-.81, .32, 1], [.81, .32, 1], [-.46, .69, -1], [.46, .69, -1], [0, 1, 0]];
const strip = [0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5, 4, 5, 6];
const fur = {position: [], normal: [], color: [], joint: [], index: []};
const v3 = (a, i) => new T.Vector3(a[3 * i], a[3 * i + 1], a[3 * i + 2]);
for (let i = 0; i < count; i += keep) {
  const root = v3(F.root, i), d = v3(F.axis, i), bend = v3(F.bend, i), k = v3(F.frizz, i), n = v3(F.hairNormal, i).normalize();
  const pig = v3(F.pigment, i), joint = [F.joint[3 * i], F.joint[3 * i + 1], F.joint[3 * i + 2]];
  const width = F.thickness[i] * Math.sqrt(keep) * 1.6;
  const base = fur.position.length / 3;
  for (const [x, u, z] of ribbon) {
    const t = d.clone().addScaledVector(bend, 2 * u - 1).addScaledVector(k, (1 - 6 * u * (1 - u)) * 5).normalize();
    const side = new T.Vector3().crossVectors(n, t).normalize();
    const p = root.clone().addScaledVector(d, u).addScaledVector(bend, u * (u - 1)).addScaledVector(k, z).addScaledVector(side, x * width);
    // the shader's dye: dark medulla at the root to weathered tips, (.53 + .53 u) brightness
    const lo = [.68, .56, .52], hi = [1.09, 1.13, 1.19], b = .53 + .53 * u;
    const c = [pig.x, pig.y, pig.z].map((v, q) => v * (lo[q] + (hi[q] - lo[q]) * u * u) * b);
    fur.position.push(...p.toArray().map(r)); fur.normal.push(...n.toArray().map(r)); fur.color.push(...c.map(r));
    fur.joint.push(...joint);
  }
  for (const s of strip) fur.index.push(base + s);
}

// Solid parts: face (headParts), lower lip (mandible) and the claws (one group per foot), bind-space triangles.
const solids = [];
function collect(group, part) {
  group.updateMatrixWorld(true);
  group.traverse(o => {
    if (!o.isMesh) return;
    const g = o.geometry.clone();
    g.applyMatrix4(o.matrixWorld);
    g.computeBoundingSphere();
    if (g.boundingSphere.radius < .006) return;   // whiskers, lid lines and the eye gleam: below a texel at play distance
    if (g.attributes.position.count > 1200) {      // the 112 x 80 nose sphere: weld and keep it indexed
      g.deleteAttribute('uv');
    }
    g.computeVertexNormals();
    const m = o.material, c = m.color ? [m.color.r, m.color.g, m.color.b] : [.36, .18, .06];
    solids.push({part, color: c.map(r), rough: m.roughness ?? .5, position: Array.from(g.attributes.position.array, r),
                 normal: Array.from(g.attributes.normal.array, r),
                 index: g.index ? Array.from(g.index.array) : Array.from({length: g.attributes.position.count}, (_, i) => i)});
  });
}
collect(B.headParts, 'head'); collect(B.mandible, 'jaw');
B.legs.forEach((l, i) => collect(l.foot, 'foot' + l.id));
const legs = B.legs.map(l => ({front: l.front, s: l.s, id: l.id, hip: l.hip.toArray(), elbow: l.elbow.toArray(), heel: l.heel.toArray()}));

// Gait cycles of solve() on flat ground, straight ahead: the body moves one stride per phase cycle, so the planted
// paws stay put (bear.js advances the phase by distance / stride). Bone matrices map bind space to the posed body.
const flat = () => 0;
function cycle(gait, run, frames) {
  const out = [], stride = 1.247;
  for (let k = 0; k < 2 * frames; k++) {
    const phase = k / frames;
    const p = {clock: phase * 1.2, phase: phase % 1, yaw: 0, drive: 1, steer: 0, gait, run, stride, x: stride * phase, z: 0, y: 0,
               size: 1, recoil: 0, side: 1, impact: 1};
    B.walk(p, flat, flat, null, null);
    if (k >= frames) out.push(B.bones.map(m => Array.from(m.elements, r)));   // second cycle: plants settled
  }
  return out;
}
const anims = {Idle: cycle(0, 0, 1), Walk: cycle(1, 0, 24), Run: cycle(1, 1, 20)};
const rest = {0: [-.65, .91, 0], 1: [.44, .94, 0], 2: [.815, .93, 0], 17: [.937, .75, 0], 15: [.839, 1.063, -.191], 16: [.839, 1.063, .191]};
for (const l of B.legs) { rest[l.id] = l.hip.toArray(); rest[l.id + 1] = l.elbow.toArray(); rest[l.id + 2] = l.heel.toArray(); }

fs.writeFileSync(OUT, JSON.stringify({skin, fur, solids, legs, rest, anims, stride: 1.247, strands: count, kept: Math.ceil(count / keep)}));
console.log(`bear: skin ${skin.position.length / 3} vertices, fur ${Math.ceil(count / keep)} of ${count} strands, ${solids.length} solids`);
