-- Sounds of the three.js version (actions.js and the ambience of main.js at 4f903fe), played from the bank that
-- tools/aiverse/audio/make_audio.py bakes (audio.json, sounds/). Presentation only.
--   paws:     the bear's animation graph fires bear.js's paw contacts (animation/bear.json walk / run notifies);
--             the footing (wet, ice, snow) comes from the taiga_core snapshot, like actions.js step()
--   actions:  swat / roar / call / mark (taiga_family gesture), hunt strikes (taiga_wildlife), digging (scoops),
--             branches snapping and trees crashing, bumps and landings (taiga_core counters)
--   ambience: the wind loop, the river loop by bank distance (main.js riverGain) and bird calls every 2.8-9.8 s

local floor, max, min = math.floor, math.max, math.min

-- view-local random numbers: the simulation RNG (math.random) must not be drawn from the view
local seed = 909
local function rnd()
  seed = (seed * 1103515245 + 12345) % 2147483648
  return seed / 2147483648
end

local now, queue = 0, {}

-- actions.js play(key, level, rate, pan, delay, cut): the cut-off is baked into the sound's name
local function play(key, level, rate, pan, delay, cut)
  local name = (cut and cut ~= 7400) and (key .. "_" .. cut) or key
  local opts = {gain = level * (.89 + .17 * rnd()), pitch = rate or 1, pan = pan or 0}
  if delay and delay > 0 then queue[#queue + 1] = {at = now + delay, name = name, opts = opts}
  else sound.play(name, opts) end
end

-- actions.js step(): one paw on the ground
local previous = -1
local function step(core, run, side, front, land)
  if core.swim then return end
  local pair = now - previous < .052
  previous = now
  local pan, rate = side * .19, 1.09 - .25 + .09 * run
  local power = (land and 1.55 or .68 + .39 * run) * (front and 1 or .84) * (pair and .68 or 1)
  local ice = (core.ice or 0) > 65
  local wet, snow = core.wet, core.snowy
  play("soft", power * (snow and .058 or .136), rate * .91, pan, 0, 500)
  if wet then play("splash", .27 * power, rate * 1.35, pan, .009, 4500)
  elseif ice then play("wood", .082 * power, rate * 1.4, pan, .006, 2050)
  elseif snow then play("snow", .20 * power, rate, pan, .003, 5050)
  else
    play("grass", power * .23, .78 * rate, pan, .006, 4200)
    play("grass", .088 * power, .69 * rate, pan, .05, 3400)
  end
end

local foley = {
  swipe = function(hit)
    play("grass", .23, 1.56, 0, 0, 3400)
    if hit then play("soft", .81, .67, 0, .012, 940); play("hit", .29, .82, 0, .019, 1450) end
  end,
  impact = function(rock) play(rock and "hit" or "wood", .37, .68); play("soft", .48, .77, 0, .026, 780) end,
  hunt = function(fish) play(fish and "splash" or "soft", .53, .85); play(fish and "splash" or "grass", .23, .7, .21, .093) end,
  dig = function(wood) play(wood and "wood" or "grass", .18, .73); play(wood and "hit" or "mud", .21, .97, -.12, .025, 3100) end,
  timber = function(fall)
    play(fall and "falling" or "breaking", .46, .63)
    play(fall and "soft" or "breaking", .32, .81, .19, .12, fall and 540 or 3900)
  end,
  voice = function(kind) play("growl", kind == "roar" and .54 or .3, kind == "roar" and .74 or 1.04, 0, 0, 2550) end,
}

local function handle(s) return s and math.tointeger(tonumber(s)) or nil end

-- the bear's speed from its positions (as taiga.lua's gait): paws are heard only while it walks
local last = nil
local speed = 0
local function moving(h)
  local x, z = game.pos(h)
  if not x then return 0 end
  x, z = fx.num(x), fx.num(z)
  if not last or last.h ~= h then last = {h = h, x = x, z = z, t = now} end
  if x ~= last.x or z ~= last.z then
    local dt = now - last.t
    if dt > 0 then
      local v = math.sqrt((x - last.x) ^ 2 + (z - last.z) ^ 2) / dt
      speed = speed + (min(v, 9) - speed) * min(1, dt * 8)
    end
    last.x, last.z, last.t = x, z, now
  elseif now - last.t > .15 then
    speed = speed * .8
  end
  return speed
end

local wind, river, nextBird = nil, nil, 2.8
local seen = {}   -- previous values of the snapshot counters

local function changed(key, value)
  local before = seen[key]
  seen[key] = value
  return before ~= nil and value ~= nil and value ~= before
end

view.on_frame(function(dt)
  now = now + dt
  for i = #queue, 1, -1 do
    local q = queue[i]
    if q.at <= now then sound.play(q.name, q.opts); table.remove(queue, i) end
  end
  if not sound.available() then return end

  local core = view.native_snapshot("taiga_core") or {}
  -- ambience
  if not wind then wind = sound.play("wind", {gain = 1, loop = true}) end
  if not river then river = sound.play("river", {gain = 0, loop = true}) end
  if river and core.bank then
    local near = max(0, min(1, 1 - core.bank / 100 / 13))
    sound.set(river, {gain = .32 * near * (1 - .8 * min(1, (core.ice or 0) / 100))})
  end
  if now >= nextBird then
    sound.play("bird", {gain = 1, pitch = 1})
    nextBird = now + 2.8 + rnd() * 7
  end

  -- paws of the player's bear
  local fam = view.native_snapshot("taiga_family") or {}
  local wild = view.native_snapshot("taiga_wildlife") or {}
  local bear = handle(wild.bear) or handle(fam.bear)
  if bear and game.alive(bear) then
    local v = moving(bear)
    local notes = view.animation_notifies(bear)
    if notes and v > .25 then
      local running = v > 3.4
      local run = max(0, min(1, (v - 2.4) / 2))
      for _, n in ipairs(notes) do
        local node = n.node
        if (node == "run") == running and (node == "walk" or node == "run") then
          local side = n.name:find("_r_") and 1 or -1
          step(core, run, side, n.name:find("fore") ~= nil, false)
        end
      end
    end
  end

  -- counters of the controller (main.js)
  if changed("snaps", core.snaps) then foley.timber(false) end
  if changed("crashes", core.crashes) then foley.timber(true) end
  if changed("landings", core.landings) then step(core, 0, 0, true, true) end
  if changed("hits", core.hits) then foley.impact(core.rock) end

  -- gestures (stage 3): swat, roar, call, mark
  local g = fam.gesture
  local kind = g and g.type or ""
  if changed("gesture", kind) and kind ~= "" then
    if kind == "swat" then foley.swipe(false)
    elseif kind == "mark" then foley.dig(true)
    elseif kind == "roar" then foley.voice("roar")
    else foley.voice("call") end
  end

  -- hunt strike: the instant the paw reaches the prey (t crosses 0)
  local hunt = wild.hunt
  local ht = hunt and hunt.t and fx.num(hunt.t) or nil
  local before = seen.huntT
  seen.huntT = ht
  if ht and before and before < 0 and ht >= 0 then foley.hunt(hunt.fish and hunt.fish ~= 0) end

  -- digging the den (stage 2 scoops)
  local s = view.native_snapshot("taiga_survival") or {}
  if changed("scoops", s.scoops) then foley.dig((s.winter or 0) == 1) end
end)
