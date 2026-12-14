// Writes the AIVERSE map of the taiga from the same functions the three.js game uses (docs/world.js),
// so both versions share one landscape: heightfield corners, water cells and every tree, rock and log.
// Usage: node tools/aiverse/make_map.mjs [size]   (default 192 cells = 192 m around the start)
import {writeFileSync, mkdirSync} from 'node:fs'
import {elevation, bankDistance, buildWorld, span, water} from '../../docs/world.js'

const size = Number(process.argv[2] || 192)
const x0 = -64, z0 = -size / 2                 // world metres of corner (0, 0); the bear starts at world (0, 0)
const out = new URL('../../taiga/maps/', import.meta.url)
mkdirSync(out, {recursive: true})

// Heightfield: (size+1)^2 corner heights in 1/16 m, int16 little-endian.
const corners = new Int16Array((size + 1) * (size + 1))
for (let cz = 0; cz <= size; cz++)
  for (let cx = 0; cx <= size; cx++)
    corners[cz * (size + 1) + cx] = Math.round(elevation(x0 + cx, z0 + cz) * 16)
writeFileSync(new URL('taiga.r16', out), Buffer.from(corners.buffer))

// Cells: water where the ground at the cell centre is under the water line. The bear wades and swims, so water
// cells are shallows (passable); the map edge is blocked.
const rows = []
let waterCells = 0
for (let cz = 0; cz < size; cz++) {
  let row = ''
  for (let cx = 0; cx < size; cx++) {
    const x = x0 + cx + .5, z = z0 + cz + .5
    const edge = cx === 0 || cz === 0 || cx === size - 1 || cz === size - 1
    const wet = elevation(x, z) < water && bankDistance(x, z) < .5
    if (wet) waterCells++
    row += edge ? '#' : wet ? '=' : '.'
  }
  rows.push(row)
}

// Trees, rocks and logs from the seeded patches of the original world (the far layout, no roots).
const world = buildWorld()
const entities = [{type: 'bear', owner: 1, pos: [-x0, -z0], facing: 90}, {type: 'taiga_spirit', owner: 2, pos: [1.5, 1.5]}]
const inside = (x, z) => x > x0 + 1 && x < x0 + size - 1 && z > z0 + 1 && z < z0 + size - 1
const r2 = v => Math.round(v * 100) / 100
const counts = {}
for (let i = Math.floor(x0 / span); i <= Math.floor((x0 + size) / span); i++)
  for (let j = Math.floor(z0 / span); j <= Math.floor((z0 + size) / span); j++) {
    const tile = world.patch(i, j)
    for (const ob of tile.blocks) {
      if (!inside(ob.x, ob.z)) continue
      let type
      if (ob.type === 'tree') type = ob.birch ? 'birch' : ob.h > 17 ? 'pine_tall' : ob.h > 11 ? 'pine' : 'pine_young'
      else if (ob.type === 'rock') type = ob.r > .9 ? 'boulder' : 'rock'
      else if (ob.type === 'log') type = 'log'
      else continue
      counts[type] = (counts[type] || 0) + 1
      const e = {type, owner: 0, pos: [r2(ob.x - x0), r2(ob.z - z0)]}
      if (ob.type === 'log') e.facing = Math.round(Math.atan2(ob.dz, ob.dx) * 180 / Math.PI + 360) % 360
      entities.push(e)
    }
  }

const map = {
  name: 'Тайга',
  size: [size, size],
  // Player 2 is the wild taiga. Its invulnerable key object (in the corner) keeps the keyUnits match from
  // ending: the game is lost only when the bear dies. Stage 3 gives this player the wildlife.
  players: [{name: 'Медведь', team: 1}, {name: 'Тайга', team: 2}],
  terrain: {rows, cornersFile: 'maps/taiga.r16'},
  entities
}
writeFileSync(new URL('taiga.json', out), JSON.stringify(map, null, 1) + '\n')
console.log(`taiga ${size}x${size}: ${waterCells} water cells, ${entities.length} entities`, counts)
