-- Тайга, stage 3 presentation (view script: local, never touches the simulation).
-- Reads the view snapshots of the native modules taiga_wildlife and taiga_family and poses the animals the way the
-- three.js version did: wildlife.js huntPose / advanceHunt (the catch), bear.js swat / roar / scratch (the bear's
-- gestures), family.js wolf pose (wind-up, leap, recoil) and dynasty.js cub climb (tilt and lift on the trunk).
-- Node poses are weights of the animation graphs in taiga/animation/*.json (static pose clips of the models), whole-body
-- tilt, lift and fading go through view.entity_fx. Times come from the snapshot (sim ticks) and run on between ticks.

local sin, cos, abs, min, max, pi = math.sin, math.cos, math.abs, math.min, math.max, math.pi
local deg = 180 / pi

local function smooth(a, b, x)
  local t = (x - a) / (b - a)
  if t < 0 then t = 0 elseif t > 1 then t = 1 end
  return t * t * (3 - 2 * t)
end
local function pulse(t, a, b, c, d) return smooth(a, b, t) * (1 - smooth(c, d, t)) end
-- Entity handles travel as decimal strings (64-bit, beyond the snapshot's fixed-point numbers).
local function handle(s) return s and math.tointeger(tonumber(s)) or nil end
local function clamp01(x) return x < 0 and 0 or (x > 1 and 1 or x) end

-- Every graph parameter of a kind, so an entity that stops being posed returns to its plain animation.
local params = {
  bear = {"bite", "jaw", "load", "reach", "brace", "shakeL", "shakeR", "swatUpL", "swatUpR", "swatHitL", "swatHitR",
          "roar", "rear", "scratchL", "scratchR", "noseDown", "lookPos", "lookNeg", "climb"},
  prey = {"fold", "kickPos", "kickNeg", "headDown", "headPos", "headNeg"},
  wolf = {"crouch", "leap", "shockPos", "shockNeg"},
}
local posed = {}      -- handle -> kind posed last frame
local clocks = {}     -- key -> {sim = last snapshot time, at = view time it was seen}
local now = 0

-- Continue a snapshot time between simulation ticks (at most one tick ahead).
local function running(key, t)
  local c = clocks[key]
  if not c or c.sim ~= t then c = {sim = t, at = now}; clocks[key] = c end
  return t + min(now - c.at, 1 / game.tick_rate())
end

-- bear.js gait: the Idle / Walk / Run clips of models/bear.glb hold one phase cycle per second; bear.js advanced the
-- phase by distance / stride (1.247 model units for a 1.545-unit-tall bear). Speed from the simulation positions.
local heights = {bear = 1.25, bear_adult = 1.25, bear_cub = .55}
local motion = {}   -- handle -> {x, z, t, speed}
local function gait(h)
  local x, z = game.pos(h)
  if not x then return 0, 0, 1 end
  x, z = fx.num(x), fx.num(z)
  local m = motion[h]
  if not m then m = {x = x, z = z, t = now, speed = 0}; motion[h] = m end
  if x ~= m.x or z ~= m.z then
    local dt = now - m.t
    if dt > 0 then
      local v = math.sqrt((x - m.x) ^ 2 + (z - m.z) ^ 2) / dt
      m.speed = m.speed + (min(v, 9) - m.speed) * min(1, dt * 8)
    end
    m.x, m.z, m.t = x, z, now
  elseif now - m.t > .15 then
    m.speed = m.speed * .8
  end
  local t = game.type_of(h)
  local stride = 1.247 * (heights[t] or 1.25) / 1.545
  return smooth(.05, .6, m.speed), smooth(2.4, 4.4, m.speed), max(.3, m.speed / stride)
end

local function apply(frame, h, kind, weights, fx)
  if not game.alive(h) then motion[h] = nil; return end
  local values = {}
  for _, p in ipairs(params[kind]) do values[p] = clamp01(weights[p] or 0) end
  if kind == "bear" then
    local g, run, rate = gait(h)
    local busy = max(weights.bite or 0, weights.climb or 0, weights.rear or 0)
    values.gait, values.run, values.walkRate, values.runRate = g * (1 - busy), run, rate, rate
  end
  view.animation(h, values)
  view.entity_fx(h, fx or {pitch = 0, roll = 0, lift = 0, opacity = 1})
  frame[h] = kind
end

-- wildlife.js huntPose(h): the bear's curves around the instant the paw reaches the prey (t = 0).
local function huntPose(t, deer, finish, wind, fish, depth)
  local higher = deer and .48 or 0
  local p = function(a, b, c, d) return pulse(t, a, b, c, d) end
  local h = {}
  local hold = p(-.24, .02, finish - .43, finish - .1)
  h.load = p(-wind, -.31, -.27, -.06)
  h.strike = p(-.32, 0, .07, .45)
  h.reach = p(-.35, -.01, .14, .56) + .4 * p(.14, .56, finish - .52, finish - .12)
  h.brace = p(-.26, .04, finish - .49, finish - .11)
  h.tug = p(.27, .53, .58, .82) + (deer and .86 * p(.9, 1.12, 1.18, 1.44) or 0)
  h.shake = sin(21 * (t - .29)) * h.tug
  h.chew = p(.62, .85, finish - .36, finish - .09) * (.5 + .5 * cos((t - .62) * 18))
  h.lift = fish and p(.1, .55, .92, 1.34) or 0
  h.jaw = .55 * p(-.28, -.06, -.04, .09) + hold * (fish and .45 or .21) + .16 * h.chew
  if fish then
    h.bite = hold * depth - (.26 + depth * .76) * h.lift + .065 * h.chew
  else
    h.bite = hold * (.92 - higher) - .26 * h.tug + .085 * h.chew
  end
  return h
end

local function frameBody(dt)
  now = now + (dt or 0)
  local frame = {}
  local wild = view.native_snapshot("taiga_wildlife") or {}
  local fam = view.native_snapshot("taiga_family") or {}
  local bear = handle(wild.bear) or handle(fam.bear)
  local hunt = wild.hunt
  local b = {}
  local bfx = {pitch = 0, roll = 0, lift = 0, opacity = 1}

  -- where the bear looks (wildlife.js focus / look: head turned to the animal ahead)
  local look = wild.look or 0
  b.lookPos = max(0, look) / .57
  b.lookNeg = max(0, -look) / .57

  local prey = hunt and handle(hunt.prey)
  if prey then
    local wind = hunt.fish and .59 or .52
    local t = running("hunt", hunt.t)
    local h = huntPose(t, hunt.deer, hunt.finish, wind, hunt.fish, hunt.depth or .5)
    b.bite = max(0, h.bite); b.jaw = h.jaw / .56; b.load = h.load; b.reach = max(h.reach, h.strike); b.brace = h.brace
    b.shakeL = max(0, h.shake) * .7; b.shakeR = max(0, -h.shake) * .7
    b.roar = .47 * h.lift   -- bear.js: the lift raises the head (+.15 pitch, roar is +.32)
    b.lookPos, b.lookNeg = 0, 0
  end
  if prey and hunt.fish then
    -- the salmon: rolled in the jaws while it thrashes, fading at the end (wildlife.js advanceHunt, fish branch)
    local t = running("hunt", hunt.t)
    local grab = smooth(-.59, 0, t)
    local fade = smooth(hunt.finish - .61, hunt.finish - .21, t)
    local roll = grab * (.18 + .26 * sin(20 * t)) * (1 - fade)
    view.entity_fx(prey, {pitch = 0, roll = roll * deg, lift = 0, opacity = 1 - fade})
    frame[prey] = "fish"
  elseif prey then
    local wind = .52
    local t = running("hunt", hunt.t)
    -- the prey: grabbed, rolled over around the ribcage, legs fold and kick, head drops, fades at the end
    local side = hunt.side or 1
    local fall = smooth(-.09, hunt.deer and .39 or .18, t)
    local kick = 1 - smooth(-.14, .28, t)
    local y = hunt.deer and .96 or .28
    local low = hunt.deer and .277 or .132
    local roll = side * fall * 1.48
    local wave = sin(13 * (wind + t))
    local pose = {fold = fall, kickPos = max(0, wave) * kick * .69 / .7, kickNeg = max(0, -wave) * kick * .69 / .7,
                  headDown = fall, headPos = max(0, -side) * fall, headNeg = max(0, side) * fall}
    local grab = smooth(-wind, 0, t)
    local fade = smooth(hunt.finish - .61, hunt.finish - .21, t)
    apply(frame, prey, "prey", pose, {pitch = 0, roll = roll * deg,
          lift = y * (1 - cos(roll)) + (low - y) * fall + (hunt.deer and .08 or .22) * sin(pi * grab), opacity = 1 - fade})
  end

  local g = fam.gesture
  if g and g.type ~= "" and not g.approaching then
    local t = running("gesture", g.t)
    local u = min(1, t / max(g.len or 1, .01))
    local side = g.side or -1
    if g.type == "swat" then
      -- bear.js: wind the paw up, sweep it across the muzzle, follow through
      local wind = smooth(0, .23, u) * (1 - smooth(.23, .41, u))
      local blow = smooth(.19, .38, u) * (1 - smooth(.45, .88, u))
      local follow = smooth(.35, .56, u) * (1 - smooth(.56, .94, u))
      local right = side > 0
      b[right and "swatUpR" or "swatUpL"] = wind
      b[right and "swatHitR" or "swatHitL"] = max(blow, .5 * follow)
      bfx.roll = side * (.21 * wind - .16 * blow - .12 * follow) * deg
      b.lookPos, b.lookNeg = 0, 0
    else
      local peak = sin(pi * u) ^ 2
      if g.type == "mark" then
        local f = .5 + .5 * cos(t * 13)
        b.rear = peak; b.scratchL = peak * f; b.scratchR = peak * (1 - f)
      elseif g.type == "roar" then
        b.roar = peak; b.jaw = peak * .52 / .56
      elseif g.type == "pair" then
        b.roar = .16 * peak; b.noseDown = .32 * peak
      end
    end
  end
  if bear then apply(frame, bear, "bear", b, bfx) end

  -- wolves, cubs, the partner (family.js wolf pose, dynasty.js climb and nose down at a shared catch)
  local fed = hunt and hunt.t and hunt.t >= .48
  for _, a in ipairs(fam.actors or {}) do
    local h = handle(a.h)
    if a.role == 5 or a.role == 7 then   -- lone wolf, pack wolf
      local crouch, leap, t = 0, 0, 1
      if a.attack then
        local e = running("atk" .. h, a.attack)
        t = e - a.wind
        if t < 0 then crouch = sin(e / a.wind * pi * .5) elseif t < .44 then leap = sin(t / .44 * pi) end
      end
      local shock, u, side = 0, 0, a.side or 0
      if a.stagger then u = running("stg" .. h, a.stagger); shock = sin(pi * min(1, u)) end
      apply(frame, h, "wolf", {crouch = crouch, leap = leap, shockPos = max(0, side) * shock, shockNeg = max(0, -side) * shock},
            {pitch = -(-.1 * crouch + leap * (.24 - t) + shock * (.54 - .87 * u)) * deg, roll = side * .37 * shock * deg,
             lift = leap * .23 - .13 * crouch + .22 * shock, opacity = 1})
    elseif a.role == 2 or a.role == 4 or a.role == 3 or a.role == 1 then
      local w, fx = {}, nil
      if a.tree then
        local tt = running("tree" .. h, a.tree)
        local q = smooth(0, 1.3, tt) * (1 - smooth(1.7, 3, tt))
        w.climb = q
        fx = {pitch = -q * 1.21 * deg, roll = 0, lift = 0, opacity = 1}
      end
      if fed and a.role == 2 and bear then
        local bx, bz = game.pos(bear)
        local cx, cz = game.pos(h)
        if bx and cx and ((fx.num(bx) - fx.num(cx)) ^ 2 + (fx.num(bz) - fx.num(cz)) ^ 2) < 9 then w.noseDown = 1 end
      end
      -- village.js labor(): nose down and raking at a work or gather point, nose down over berries
      if a.task == 7 or a.task == 9 then w.noseDown = (.47 + .14 * cos(now * 6.6 * 2)) / .75
      elseif a.task == 2 then w.noseDown = .47 / .75 end
      apply(frame, h, "bear", w, fx)
    end
  end

  -- entities posed last frame and not now: back to their plain animation
  for h, kind in pairs(posed) do
    if not frame[h] and game.alive(h) then
      view.animation(h, nil)
      view.entity_fx(h, nil)
    end
  end
  posed = frame
end
local reported = false
view.on_frame(function(dt)
  local ok, err = pcall(frameBody, dt)
  if not ok and not reported then reported = true; print("taiga.lua: " .. tostring(err)) end   -- AIVERSE_SCRIPT_LOG shows it
end)
