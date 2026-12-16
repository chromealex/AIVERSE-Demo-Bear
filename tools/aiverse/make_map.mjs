// Writes the AIVERSE map of the taiga from the same functions the three.js game uses (tools/aiverse/reference/world.js),
// so both versions share one landscape: heightfield corners, water cells and ground layers.
// Usage: node tools/aiverse/make_map.mjs [size]   (default 800 cells = 800 m around the start)
import {writeFileSync, mkdirSync} from 'node:fs'
import {elevation, bankDistance, water, trail, smooth, hash} from './reference/world.js'

const size = Number(process.argv[2] || 800)
const x0 = -size / 2, z0 = -size / 2        // world metres of corner (0, 0) (TaigaWorld.h kOriginX / Z); the bear starts at world (0, 0)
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

// Trees, rocks and logs are not entities: taiga_core draws them from the same seeded patches (World.cpp) around the bear.
// Ground layers of forest.js fragment() (id 2), one per cell: 0 moss cushions, 1 needle litter, 2 worn soil of the
// trail, 3 river pebbles. The world.js trail / swale / bank terms decide, a hash stands in for the moss texture noise.
const material = []
for (let cz = 0; cz < size; cz++) {
  let row = ''
  for (let cx = 0; cx < size; cx++) {
    const x = x0 + cx + .5, z = z0 + cz + .5
    const f = hash(cx, cz, 4471) % 1000 / 1000
    const path = 1 - smooth(.04, 1.08, Math.abs(z - trail(x)) + 1.23 * (f - .23) + .14 * Math.sin(4.1 * z + .7 * x))
    const swale = Math.sin(.94 * x + .48 * z) + Math.sin(z * 1.76 - .86 * x)
    const cushion = smooth(.03, 1.09, .39 * swale + 2.55 * (f - .13))
    row += bankDistance(x, z) < .35 ? '3' : path > .5 ? '2' : cushion > .45 ? '0' : '1'
  }
  material.push(row)
}

const entities = [{type: 'bear', owner: 1, pos: [-x0, -z0], facing: 90}, {type: 'taiga_spirit', owner: 2, pos: [1.5, 1.5]}]

const map = {
  name: 'Тайга',
  size: [size, size],
  // Player 2 is the wild taiga. Its invulnerable key object (in the corner) keeps the keyUnits match from
  // ending: the game is lost only when the bear dies. Stage 3 gives this player the wildlife.
  players: [{name: 'Медведь', team: 1}, {name: 'Тайга', team: 2}],
  terrain: {rows, cornersFile: 'maps/taiga.r16'},
  terrainMaterial: material,
  // PHYSIS climate grid over the map (16 m cells). Snow and ice follow the game's calendar, not the weather:
  // taiga_survival is their one writer (snowIce external, physis::writeSnowIce); dry air keeps PHYSIS from
  // raining or snowing on its own.
  physis: {
    enabled: true,
    grid: {originX: 0, originZ: 0, width: Math.ceil(size / 16), height: Math.ceil(size / 16), cellSizeMeters: 16, seed: 1},
    climate: {baseTemperature: 5, baseHumidity: 0.3},
    snowIce: 'external'
  },
  entities
}
writeFileSync(new URL('taiga.json', out), JSON.stringify(map, null, 1) + '\n')
console.log(`taiga ${size}x${size}: ${waterCells} water cells, ${entities.length} entities`)
