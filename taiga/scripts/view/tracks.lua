-- Snow tracks of the three.js version (tracks.js at 4f903fe). Presentation only: prints live in this script and are
-- drawn every frame with view.draw_ground from the atlas ui/tracks/prints.png (tools/aiverse/make_tracks.py).
--   the player's bear: one print per paw contact of its gait (animation/bear.json walk / run notifies, the same
--                      contacts bear.js stamped), fore- and hind-paw shapes, scaled with the model
--   other animals:     tracks.js stride(): a print each time a leg crosses its contact phase; here a print per half
--                      stride of distance travelled, alternating sides (deer hoof pairs, wolf pads, hare fore / hind)
-- Prints appear only on snow (the taiga_core footing: snowy, not ice, not wet), fade over their life (tracks.js life
-- 26 / 18 / 13 by kind, scaled by size) and keep two bounded batches, so wildlife never evicts the player's trail.

local sqrt, min, max = math.sqrt, math.min, math.max

local ATLAS = "ui/tracks/prints.png"
local SPAN = .4                 -- metres of ground one atlas cell covers (make_tracks.py)
local LIFE_SCALE = 3.5          -- tracks.js counted life in fresh-snow time; seconds of a calm snow cover here
local now = 0

local function batch(count)
  return {count = count, next = 1, list = {}}
end
local own, others = batch(320), batch(1280)

local function life(kind, size)
  return (kind < 2 and 26 or kind < 4 and 18 or 13) * sqrt(size) * LIFE_SCALE
end

local function groundY(x, z)
  local h = game.height(x, z)
  return h and fx.num(h) or 0
end

-- One print: four corners on the ground, uv into the atlas cell of `kind`; forward (fx, fz) is the print's +u.
local function put(target, x, z, fx, fz, kind, size)
  local half = SPAN * .5 * size
  local rx, rz = -fz, fx
  local u0, u1 = kind / 6, (kind + 1) / 6
  local corners = {}
  for i, c in ipairs({{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) do
    local px = x + (c[1] * fx + c[2] * rx) * half
    local pz = z + (c[1] * fz + c[2] * rz) * half
    local y = groundY(px, pz)
    corners[i] = {px, y + .035, pz, c[1] < 0 and u0 or u1, c[2] < 0 and 0 or 1}
  end
  target.list[target.next] = {c = corners, born = now, life = life(kind, size)}
  target.next = target.next % target.count + 1
end

local function handle(s) return s and math.tointeger(tonumber(s)) or nil end

local function facing(h)
  local fx_, fz_ = game.facing(h)
  if not fx_ then return 1, 0 end
  fx_, fz_ = fx.num(fx_), fx.num(fz_)
  local l = sqrt(fx_ * fx_ + fz_ * fz_)
  if l < 1e-6 then return 1, 0 end
  return fx_ / l, fz_ / l
end

-- bear.js leg(): fore paws .447 m ahead of the body origin, hind paws .656 m behind, .196 m to each side; the print
-- centre sits about .155 m ahead of the heel (contacts[i] = x + .055). The model is the 1.545 m bear of bear.js scaled
-- to the unit's height (taiga.lua heights).
local heights = {bear = 1.25, bear_adult = 1.25, bear_cub = .55}
local function bearPrint(h, side, front)
  local x, z = game.pos(h)
  if not x then return end
  x, z = fx.num(x), fx.num(z)
  local fx_, fz_ = facing(h)
  local size = (heights[game.type_of(h)] or 1.25) / 1.545
  local u = (front and .602 or -.543) * size
  local v = side * .196 * size
  put(own, x + u * fx_ - v * fz_, z + u * fz_ + v * fx_, fx_, fz_, front and 0 or 1, size)
end

-- tracks.js stride() for animals without gait notifies: kind per type, half a stride between prints.
local walkers = {
  deer = {kind = 3, stride = .62, size = 1},
  hare = {kind = 4, stride = .34, size = 1},
  wolf = {kind = 2, stride = .52, size = 1},
  bear_adult = {kind = 0, stride = .98, size = 1.25 / 1.545},
  bear_cub = {kind = 0, stride = .5, size = .55 / 1.545},
}
local paths = {}   -- handle -> {x, z, run, side}

local function walk(h, w)
  local x, z = game.pos(h)
  if not x then return end
  x, z = fx.num(x), fx.num(z)
  local p = paths[h]
  if not p then paths[h] = {x = x, z = z, run = 0, side = 1, seen = now}; return end
  p.seen = now
  local d = sqrt((x - p.x) ^ 2 + (z - p.z) ^ 2)
  p.x, p.z = x, z
  if d > 3 then p.run = 0; return end   -- a teleport, not a step
  p.run = p.run + d
  if p.run < w.stride then return end
  p.run = p.run % w.stride
  local fx_, fz_ = facing(h)
  local v = p.side * .09 * w.size
  local kind = w.kind
  if kind == 4 and p.side < 0 then kind = 5 end   -- hares: long hind feet after the forefeet
  if kind == 0 then kind = p.side > 0 and 0 or 1 end
  put(others, x - v * fz_, z + v * fx_, fx_, fz_, kind, w.size)
  p.side = -p.side
end

local function draw(target, verts)
  for i = 1, #target.list do
    local p = target.list[i]
    if p then
      local age = now - p.born
      if age >= p.life then
        target.list[i] = false
      else
        -- tracks.js: the print fills in towards the end of its life
        local a = math.floor(255 * min(1, 2.2 * (1 - age / p.life)) + .5)
        local rgba = 0xd4d9de00 + math.floor(a * .85)   -- the shaded snow of the terrain, a little softer than the bake
        local c = p.c
        for _, k in ipairs({1, 2, 3, 1, 3, 4}) do
          local q = c[k]
          verts[#verts + 1] = q[1]; verts[#verts + 1] = q[2]; verts[#verts + 1] = q[3]
          verts[#verts + 1] = q[4]; verts[#verts + 1] = q[5]; verts[#verts + 1] = rgba
        end
      end
    end
  end
end

local scan = 0
view.on_frame(function(dt)
  now = now + dt
  local core = view.native_snapshot("taiga_core") or {}
  local snow = core.snowy and not core.swim and (core.ice or 0) <= 1

  if snow then
    local fam = view.native_snapshot("taiga_family") or {}
    local wild = view.native_snapshot("taiga_wildlife") or {}
    local bear = handle(wild.bear) or handle(fam.bear)
    if bear and game.alive(bear) and (core.climb or 0) == 0 then
      for _, n in ipairs(view.animation_notifies(bear) or {}) do
        if n.node == "walk" or n.node == "run" then
          bearPrint(bear, n.name:find("_r_") and 1 or -1, n.name:find("fore") ~= nil)
        end
      end
    end
    -- animals near the bear, a few times a second (their steps are long)
    scan = scan - dt
    if scan <= 0 and bear and game.alive(bear) then
      scan = .1
      local bx, bz = game.pos(bear)
      bx, bz = fx.num(bx), fx.num(bz)
      for t, w in pairs(walkers) do
        for _, h in ipairs(game.units{type = t, x = bx, z = bz, radius = 70}) do walk(h, w) end
      end
      for h, p in pairs(paths) do if now - p.seen > 2 then paths[h] = nil end end
    end
  else
    paths = {}
  end

  local verts = {}
  draw(others, verts)
  draw(own, verts)
  if #verts > 0 then view.draw_ground(verts, {image = ATLAS, layer = 2}) end
end)
