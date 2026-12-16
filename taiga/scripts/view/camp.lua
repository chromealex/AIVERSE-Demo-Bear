-- Тайга, stage 4: the camp HUD, the planning panel and the field book of the three.js original
-- (docs/construction.js, docs/journal.js, docs/atlas.js), drawn from the view snapshots of taiga_construction and
-- taiga_journeys. Presentation only: every change goes through rules commands (send / view.send), which the native
-- modules validate in the simulation. Documents: ui/hud/camp.rml, plan.rml, book.rml.

local fmt = string.format
local planOpen, bookOpen, bookPage = false, false, "trips"
local bookScroll = 0
local lastBook, lastTrips, lastTown = nil, nil, nil
local drag, lastAimSend, pendingAim = false, -1, nil
local clock = 0
local townOpen, townAngle, townZoom = false, 0, 1

-- ---------------------------------------------------------------- screen helpers
local function project(x, z, y) local sx, sy, on = view.to_screen(x, z, y or 0) return sx, sy, on end

-- Rotation of an "up" arrow on screen from one map point to another (the original rotates its arrows by the bearing).
local function arrowStyle(from, to)
    if not from or not to then return "" end
    local ax, ay = project(from.x, from.z)
    local bx, by = project(to.x, to.z)
    if not ax or not bx then return "" end
    local deg = math.deg(math.atan(bx - ax, -(by - ay)))
    return fmt("transform: rotate(%.1fdeg);", deg)
end

-- Window points per RmlUi pixel: the documents get pointer positions in framebuffer pixels.
local function pixelRatio()
    local cam = view.camera()
    if not cam or not cam.width then return 1 end
    local sx = project(cam.x, cam.z)
    if not sx or sx <= 0 then return 1 end
    return cam.width / (2 * sx)
end

-- The ground point under a window point: Newton steps on view.to_screen around the bear (the original casts a ray
-- against world.ground; the panel only aims within 6.7 m of the bear, where the ground is close to the bear's height).
local function groundAt(px, py, start, y)
    local x, z = start.x, start.z
    for _ = 1, 8 do
        local sx, sy = project(x, z, y)
        local ex, ey = px - sx, py - sy
        if ex * ex + ey * ey < 0.25 then break end
        local ax, ay = project(x + 0.5, z, y)
        local bx, by = project(x, z + 0.5, y)
        local j11, j21 = (ax - sx) / 0.5, (ay - sy) / 0.5
        local j12, j22 = (bx - sx) / 0.5, (by - sy) / 0.5
        local det = j11 * j22 - j12 * j21
        if math.abs(det) < 1e-6 then return nil end
        x = x + (j22 * ex - j12 * ey) / det
        z = z + (-j21 * ex + j11 * ey) / det
    end
    return {x = x, z = z}
end

-- ---------------------------------------------------------------- camp HUD (always on)
local function campHud(c, j)
    if not c then ui.set("camp_hidden", true) return end
    local planning = c.plan and c.plan.open
    ui.set("camp_hidden", planning or bookOpen)
    ui.set("camp_menu", c.buildMenu and not c.working)
    ui.set("camp_message", c.message or "")
    ui.set("camp_arrow", c.target and not c.working)
    ui.set("camp_arrow_style", c.target and arrowStyle(c.bear, c.targetAt) or "")
    ui.set("camp_action", (c.action and c.action ~= "") and (c.action .. " · G") or "")
    -- journal.js report(): the dynasty guide (taiga_family), overridden by a trip / tracking / waypoint (journeys)
    local f = view.native_snapshot("taiga_family") or {}
    local fg = f.guide or {}
    local g = j and j.guide or {}
    if not g.shown then
        local at = fg.x and {x = fg.x, z = fg.z} or nil
        local d = at and math.floor(math.sqrt((at.x - c.bear.x) ^ 2 + (at.z - c.bear.z) ^ 2) + 0.5) or 0
        g = {shown = (fg.title or "") ~= "", title = fg.title, task = fg.task, target = d > 0, at = at,
             distance = d > 0 and (d .. " м") or nil}
    end
    ui.set("guide_shown", g.shown or false)
    ui.set("guide_title", g.title or "Журнал рода")
    ui.set("guide_task", (g.task or "") .. (g.distance and (" · " .. g.distance) or ""))
    ui.set("guide_arrow", g.target or false)
    ui.set("guide_arrow_style", g.target and arrowStyle(c.bear, g.at) or "")
    ui.set("guide_age", (j and j.tracking) and "Обоняние · N выкл." or (j and j.trip) and "Экспедиция · карта X" or (f.generation or ""))
    ui.set("guide_condition", (fg.event and fg.event ~= "" and fg.event ~= "Тихий год") and fg.event or "")
    ui.set("guide_goal", (fg.stage and fg.stage ~= "") and (fg.stage .. " · " .. (fg.name or "")) or "")
    ui.set("guide_action", (fg.action and fg.action ~= "" and not c.working) and (fg.action .. " · F") or "")
    ui.set("village_shown", c.village and not planning)
    if c.village then
        local dx, dz = c.villageAt.x - c.bear.x, c.villageAt.z - c.bear.z
        local d = math.sqrt(dx * dx + dz * dz)
        ui.set("village_arrow", d > 12)
        ui.set("village_arrow_style", d > 12 and arrowStyle(c.bear, c.villageAt) or "")
        ui.set("village_job", d > 12 and (math.ceil(d) .. " м") or (c.villageTask or "Обзор лагеря"))
        ui.set("village_shown", c.village and not planning and not townOpen)
    end
end

-- ---------------------------------------------------------------- planning panel
local function ghost(p)
    local g = p.ghost
    if not g then return end
    local t = g.yaw * 2 * math.pi
    local fx, fz = math.sin(t), math.cos(t)       -- forward (depth)
    local rx, rz = math.cos(t), -math.sin(t)      -- right (width)
    local y = (g.y or 0) + 0.06
    local color = g.remove and 0xff7d5aa0 or (p.enabled and 0x9fe0a590 or 0xff8c6490)
    local function corner(a, b) return g.x + fx * a + rx * b, y, g.z + fz * a + rz * b end
    local d, w = g.depth, g.width
    local verts = {}
    local function tri(a1, b1, a2, b2, a3, b3)
        for _, ab in ipairs({{a1, b1}, {a2, b2}, {a3, b3}}) do
            local x, yy, z = corner(ab[1], ab[2])
            verts[#verts + 1] = x; verts[#verts + 1] = yy; verts[#verts + 1] = z; verts[#verts + 1] = color
        end
    end
    tri(-d, -w, d, -w, d, w)
    tri(-d, -w, d, w, -d, w)
    if g.work then  -- where the bear will stand: a small diamond
        local s = 0.25
        for _, q in ipairs({{s, 0, 0, s, -s, 0}, {s, 0, -s, 0, 0, -s}}) do
            for k = 1, 5, 2 do
                verts[#verts + 1] = g.work.x + q[k]; verts[#verts + 1] = y; verts[#verts + 1] = g.work.z + q[k + 1]
                verts[#verts + 1] = 0xffe0a6c0
            end
        end
    end
    view.draw_ground(verts, {layer = 2})
end

local function planPanel(c)
    local p = c and c.plan
    local open = p and p.open or false
    if open ~= planOpen then
        planOpen = open
        if open then ui.open("plan") else ui.close("plan"); drag = false end
    end
    if not open then return end
    -- stock tray (queue())
    local stock, short = {}, false
    for i = 1, 3 do
        local need = c.need[i] or 0
        local orders = #c.orders > 0
        stock[i] = {index = i - 1, name = c.resources[i], count = c.stock[i] .. (orders and ("/" .. need) or ""), short = need > c.stock[i]}
    end
    ui.set("plan_stock", stock)
    ui.set("plan_stock_hint", #c.orders > 0 and "В запасе / нужно ещё · нажмите для поиска" or "Нажмите на материал, чтобы найти его")
    local buttons = {}
    for i = 1, 7 do
        local on = p.kind == i - 1
        buttons[i] = {index = i - 1, name = p.names[i], on = on, off = (i == 1 and p.denPlaced),
                      icon = "../plan" .. (i - 1) .. (on and "_on" or "") .. ".png"}
    end
    ui.set("plan_buttons", buttons)
    ui.set("plan_cost", p.cost or "")
    ui.set("plan_info", p.info or "")
    ui.set("plan_reason", p.reason or "")
    ui.set("plan_bad", p.bad or false)
    ui.set("plan_ok", p.ok or "")
    ui.set("plan_enabled", p.enabled or false)
    ui.set("plan_turns", p.turns or false)
    ui.set("plan_orders_shown", #c.orders > 0)
    ui.set("plan_orders", c.orders)
    ui.set("plan_finish", "К стройке · " .. #c.orders)
    ghost(p)
    -- the original's planning view: closer, steeper camera over the bear
    view.set_camera({x = c.bear.x, z = c.bear.z, pitch = 62, zoom = 10})
    -- a drag on the ground re-aims at most ten times a second
    if pendingAim and clock - lastAimSend >= 0.1 then
        view.send("plan_aim", {at = pendingAim})
        pendingAim, lastAimSend = nil, clock
    end
end

local function aimAt(mx, my)
    local c = view.native_snapshot("taiga_construction")
    if not (c and c.plan and c.plan.open) then return end
    local r = pixelRatio()
    local hit = groundAt(mx / r, my / r, c.plan.aim, c.plan.ghost and c.plan.ghost.y or 0)
    if hit then pendingAim = hit end
end
-- One-argument commands from the documents (RmlUi data expressions have no table literals): {id, arg name, value}.
ui.on("cmd", function(a) view.send(a[1], {[a[2]] = a[3]}) end)
ui.on("aim_down", function(a) drag = true; aimAt(a[1], a[2]) end)
ui.on("aim_move", function(a) if drag then aimAt(a[1], a[2]) end end)
ui.on("aim_up", function() drag = false end)
local function confirmPlan()
    local c = view.native_snapshot("taiga_construction")
    local p = c and c.plan
    if not (p and p.open and p.enabled) then return end
    if p.kind == 0 then  -- the den: taiga_survival marks the entrance there
        view.send("build_den", {at = {x = p.aim.x, z = p.aim.z}})
        view.send("plan_close", {})
    else
        view.send("plan_confirm", {})
    end
end
ui.on("confirm", confirmPlan)

-- ---------------------------------------------------------------- field book
local titles = {family = "Медвежий род", trips = "Карта угодий", skills = "Навыки медведя"}

local function bookData(j)
    ui.set("book_page", bookPage)
    ui.set("book_title", titles[bookPage])
    local f = view.native_snapshot("taiga_family") or {}
    ui.set("book_generation", f.generation or "")
    -- journal.js show(): tasks with their done marks; records = tales, the camp's lines, the chronicle
    local tasks = {}
    for i, t in ipairs(f.tasks or {}) do tasks[i] = {text = t, done = (f.done or {})[i] or false} end
    local records = {}
    for _, t in ipairs(f.tales or {}) do records[#records + 1] = t end
    local c = view.native_snapshot("taiga_construction") or {}
    for _, t in ipairs(c.records or {}) do records[#records + 1] = t end
    for _, t in ipairs(f.chronicle or {}) do records[#records + 1] = t end
    ui.set("family", {subtitle = f.subtitle or "", years = f.years or "", kills = f.kills or "", deeds = f.deeds or "",
                      questTitle = f.questTitle or "", story = f.story or "", tasks = tasks, inherit = f.inherit or {},
                      tales = records, has_tales = #records > 0})
    if not j then return end
    -- map: atlas.js drawMap framing. The 800 x 406 canvas of the original, shown 572 dp wide: centre and scale from
    -- the bear, home and goals (at most 3 px per metre), north (+X) up, the baked atlas.png (1 m per pixel) under it.
    local size = j.mapSize or 800
    local k = 572 / 800
    local all = {j.bear, j.home}
    for _, g in ipairs(j.goals or {}) do all[#all + 1] = g end
    local x0, x1, z0, z1 = math.huge, -math.huge, math.huge, -math.huge
    for _, a in ipairs(all) do
        x0 = math.min(x0, a.x); x1 = math.max(x1, a.x); z0 = math.min(z0, a.z); z1 = math.max(z1, a.z)
    end
    local cx, cz = (x0 + x1) / 2, (z0 + z1) / 2
    local scale = math.min(3, 330 / math.max(1e-6, x1 - x0), 702 / math.max(1e-6, z1 - z0))
    local function u(a) return 400 + (a.z - cz) * scale end
    local function v(a) return 203 - (a.x - cx) * scale end
    local function at(p) return fmt("left:%.1fdp;top:%.1fdp;", u(p) * k, v(p) * k) end
    local mapStyle = fmt("left:%.1fdp;top:%.1fdp;width:%.1fdp;height:%.1fdp;", (400 - cz * scale) * k,
                         (203 - (size - cx) * scale) * k, size * scale * k, size * scale * k)
    local goals = {}
    for i, g in ipairs(j.goals or {}) do
        goals[i] = {index = i, id = g.id or "", label = tostring(i), title = g.title, detail = g.detail, reward = g.reward or "",
                    style = at(g), off = j.blocked and not j.trip}
    end
    local huts = {}
    for i, h in ipairs(j.huts or {}) do huts[i] = {index = i - 1, title = h.title, detail = h.detail, style = at(h)} end
    local hot = {}
    for i, a in ipairs(j.areas or {}) do hot[i] = {style = at(a)} end
    ui.set("trips", {stats = j.tripStats, mapStyle = mapStyle, homeStyle = at(j.home), meStyle = at(j.bear),
                     goals = goals, huts = huts, areas = hot, alert = j.alert, active = j.trip})
    local list = {}
    for i, s in ipairs(j.skills or {}) do
        list[i] = {name = s.name, points = s.points, effect = s.effect, hint = s.hint, style = fmt("width:%.0f%%;", (s.fill or 0) * 100)}
    end
    ui.set("skills", {list = list, scentButton = j.scentButton, localGame = j.localGame})
end

local function openBook(on)
    if on == bookOpen then return end
    bookOpen = on
    view.send("ui_mode", {mode = on and 1 or 0})   -- the simulation ignores the bear's keys behind the book
    if on then
        bookData(view.native_snapshot("taiga_journeys"))
        ui.open("book")
        view.ui_call("game.pause")
    else
        ui.close("book")
        view.ui_call("game.resume")
    end
end
ui.on("book_close", function() openBook(false) end)
ui.on("book_open", function() openBook(true) end)
-- succession: the original asks with confirm(); here a confirm panel in the book, then the rules command "heir"
local heirAsk = nil
ui.on("heir_pick", function(a) heirAsk = a[1]; ui.set("heir_ask", true) end)
ui.on("heir_no", function() heirAsk = nil; ui.set("heir_ask", false) end)
ui.on("heir_yes", function()
    if heirAsk ~= nil then view.send("heir", {cub = heirAsk}) end
    heirAsk = nil; ui.set("heir_ask", false); openBook(false)
end)
ui.on("book_page", function(a) bookPage = a[1]; bookScroll = 0; ui.set("book_scroll", "margin-top:0dp;"); bookData(view.native_snapshot("taiga_journeys")) end)
-- The dialog scrolls with the wheel (about 40 dp a notch), down to 900 dp of content.
ui.on("book_scroll", function(a)
    bookScroll = math.max(0, math.min(900, bookScroll + (tonumber(a[1]) or 0) * 40))
    ui.set("book_scroll", string.format("margin-top:%ddp;", -bookScroll))
end)
ui.on("trip_pick", function(a)
    local j = view.native_snapshot("taiga_journeys")
    if not j then return end
    if j.trip then view.send("trip_navigate", {hut = -1}); openBook(false); return end
    local g = j.goals[a[1]]
    if g and not j.blocked then view.send("trip_" .. g.id, {}); openBook(false) end
end)
ui.on("trip_cancel", function() view.send("trip_cancel", {}) end)
ui.on("hut_pick", function(a)
    local j = view.native_snapshot("taiga_journeys")
    local h = j and j.huts and j.huts[a[1] + 1]
    view.send("trip_navigate", {hut = (h and h.active) and -1 or a[1]})
    openBook(false)
end)
ui.on("track", function() view.send("trip_track", {}); openBook(false) end)

-- Esc / Android Back: close the book or the panel first (the original's Escape in planning and in the dialog).
ui.on("back", function()
    if bookOpen then openBook(false) return true end
    if planOpen then view.send("plan_close", {}) return true end
    if townOpen then exitTown() return true end
    return false
end)

-- ---------------------------------------------------------------- camp overview (construction.js enterTown / townView)

local function exitTown()
    if not townOpen then return end
    townOpen = false
    view.send("ui_mode", {mode = 0})
    ui.close("town")
end
local function enterTown()
    if townOpen then exitTown() return end
    local c = view.native_snapshot("taiga_construction")
    if not c or planOpen or bookOpen then return end
    local t = c.town
    if t and t.alert then view.notice("Сначала защитите семью", {duration = 3}) return end
    if t and t.food < 12 then view.notice("Сначала найдите еду", {duration = 3}) return end
    if c.working then view.notice("Остановитесь на суше", {duration = 3}) return end
    if not c.village then view.notice("Сначала разметьте берлогу или поставьте постройку", {duration = 3}) return end
    local dx, dz = c.villageAt.x - c.bear.x, c.villageAt.z - c.bear.z
    if dx * dx + dz * dz > 144 then view.notice("Вернитесь в лагерь по стрелке", {duration = 3}) return end
    townAngle = t.yaw * 2 * math.pi - math.pi / 2 + 0.88   -- the original's v.yaw + .88 (radians)
    townZoom = 1
    townOpen = true
    view.send("ui_mode", {mode = 2})
    ui.set("town", t)
    ui.open("town")
end
ui.on("town", enterTown)
ui.on("town_exit", exitTown)
local function townKey(k)
    if k == "left" then townAngle = townAngle + math.pi / 6
    elseif k == "right" then townAngle = townAngle - math.pi / 6
    elseif k == "in" then townZoom = math.max(0.58, townZoom - 0.14)
    elseif k == "out" then townZoom = math.min(1.6, townZoom + 0.14) end
end
ui.on("town_key", function(a) townKey(a[1]) end)

local function townView(c)
    if not townOpen then return end
    local t = c and c.town
    if not t or t.alert or t.food < 12 or bookOpen or planOpen then exitTown() return end
    ui.set("town", t)
    ui.set("town_goal", c.villageTask or "")
    ui.set("town_clock", "Сытость " .. math.ceil(t.food) .. "%")
    -- camera on the camp: the original stands at (-cos a, sin a) * .64 out and .77 up, 14.5 m and more away
    local cam = view.camera()
    local aspect = (cam and cam.width and cam.height and cam.width > 0) and cam.height / cam.width or 0.56
    local dx, dz = -math.cos(townAngle), math.sin(townAngle)
    view.set_camera({x = c.villageAt.x, z = c.villageAt.z, pitch = math.deg(math.atan(0.77, 0.64)),
                     yaw = math.deg(math.atan(-dx, -dz)), zoom = math.max(14.5, 15 * aspect) * townZoom})
end

-- ---------------------------------------------------------------- keys (docs/main.js keydown)
-- G / V / J / N / X / M are game keys (input/actions.json → topDown.moduleActions → the commands of taiga_construction / taiga_journeys), taken
-- by taiga_construction and taiga_journeys; their press counters (book, tripsKey, townKey) open the book and the
-- overview below. The keys here are the original's panel keys: planning (construction.js key), the overview
-- (townKey) and Space / P.
local planKinds = {Num1 = 0, Num2 = 1, Num3 = 2, Num4 = 3, Num5 = 4, Num6 = 5, Num7 = 6}
local nudges = {W = 0, Up = 0, S = 1, Down = 1, A = 2, Left = 2, D = 3, Right = 3}
local townKeys = {Q = "left", Left = "left", E = "right", Right = "right", Equal = "in", Minus = "out"}
ui.on("keydown", function(e)
    local k = e.key
    if e.ctrl or e.alt or e.super then return false end
    if townOpen then
        -- the overview takes every key (consumed below, so no game key reaches the match): M / V close it
        if k == "M" or k == "V" then exitTown()
        elseif townKeys[k] then townKey(townKeys[k]) end
        return k ~= "Tab"
    end
    if planOpen then
        -- the panel takes every key (consumed below): V / B close it
        if k == "V" or k == "B" then view.send("plan_close", {})
        elseif k == "Q" or k == "E" then view.send("plan_turn", {dir = k == "Q" and 1 or -1})
        elseif k == "Enter" or k == "Space" then confirmPlan()
        elseif planKinds[k] then view.send("plan_kind", {kind = planKinds[k]})
        elseif nudges[k] then view.send("plan_nudge", {dir = nudges[k]}) end
        return k ~= "Tab"
    end
    -- main.js: the open book takes only J / X (journal.js toggle closes it). The game is paused meanwhile and the
    -- client hands keydown to view scripts only while playing, so until it also does so when paused the book
    -- closes with its ✕ button or Esc.
    if bookOpen then
        if k == "J" or k == "X" then openBook(false) return true end
        return false
    end
    if k == "Space" or k == "P" then view.ui_call("game.pause") return true end
    return false
end)

-- ---------------------------------------------------------------- the three.js save (once, into an empty camp)
local legacyQueue, legacyState = nil, "wait"
local function legacyStep(c)
    if legacyState == "done" or not c then return end
    if legacyQueue == nil then
        if not c.legacyOpen then legacyState = "done" return end
        local ok, status, text = view.ui_call("taiga_legacy")
        if not ok or status == "none" then legacyState = "done" return end
        if status ~= "ready" then return end
        -- 3 bytes per word, 16 words per command; FNV-1a (31 bits) checks the whole text in the simulation
        legacyQueue = {}
        local words, fnv = {}, 2166136261
        for i = 1, #text, 3 do
            local a, b, d = text:byte(i, i + 2)
            words[#words + 1] = (a << 16) | ((b or 0) << 8) | (d or 0)
        end
        for i = 1, #text do fnv = ((fnv ~ text:byte(i)) * 16777619) & 0xffffffff end
        for seq = 0, (#words - 1) // 16 do
            local args = {seq = seq}
            for k = 0, 15 do args["w" .. k] = words[seq * 16 + k + 1] or 0 end
            legacyQueue[#legacyQueue + 1] = {"legacy_chunk", args}
        end
        legacyQueue[#legacyQueue + 1] = {"legacy_end", {bytes = #text, hash = fnv & 0x7fffffff}}
    end
    for _ = 1, 8 do
        local cmd = table.remove(legacyQueue, 1)
        if not cmd then break end
        view.send(cmd[1], cmd[2])
        if cmd[1] == "legacy_end" then view.ui_call("taiga_legacy_done"); legacyState = "done" end
    end
end

-- ---------------------------------------------------------------- frame
for k, v in pairs({camp_hidden = true, camp_menu = false, camp_message = "", camp_arrow = false, camp_arrow_style = "",
                   camp_action = "", guide_shown = false, guide_title = "", guide_task = "", guide_arrow = false,
                   guide_arrow_style = "", village_shown = false, village_arrow = false, village_arrow_style = "", village_job = "",
                   plan_stock = {}, plan_stock_hint = "", plan_buttons = {}, plan_cost = "", plan_info = "", plan_reason = "",
                   plan_bad = false, plan_ok = "", plan_enabled = false, plan_turns = false, plan_orders_shown = false,
                   plan_orders = {}, plan_finish = "", heir_ask = false, guide_age = "", guide_condition = "", guide_goal = "", guide_action = "",
                   book_page = bookPage, book_scroll = "margin-top:0dp;", book_title = "", book_generation = "",
                   family = {tasks = {}, inherit = {}, tales = {}}, trips = {goals = {}, huts = {}, areas = {}},
                   skills = {list = {}}, town = {team = {}}, town_goal = "", town_clock = ""}) do ui.set(k, v) end
ui.open("camp")
view.on_frame(function(dt)
    clock = clock + (dt or 0)
    local c = view.native_snapshot("taiga_construction")
    local j = view.native_snapshot("taiga_journeys")
    if j then
        -- journal.js toggle(page): J opens the family page, X the expeditions, either closes the open book
        if lastBook ~= nil and j.book ~= lastBook then if not bookOpen then bookPage = "family" end; openBook(not bookOpen) end
        if lastTrips ~= nil and j.tripsKey ~= lastTrips then if not bookOpen then bookPage = "trips" end; openBook(not bookOpen) end
        lastBook, lastTrips = j.book, j.tripsKey
    end
    if c then
        if lastTown ~= nil and c.townKey ~= lastTown then enterTown() end   -- enterTown toggles like the original
        lastTown = c.townKey
    end
    legacyStep(c)
    campHud(c, j)
    planPanel(c)
    townView(c)
    if bookOpen then bookData(j) end
end)
