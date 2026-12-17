-- Тайга: the survival HUD of the three.js original (docs/index.html #survival, footer .keys, header .brand), drawn
-- from the view snapshots of taiga_survival (its HUD values) and taiga_wildlife (the game tally). Presentation only.
-- Document: ui/hud/taiga.rml. Replaces the text overlays of the first port.

local seasons = {[0] = "ОСЕНЬ", "ЗИМА", "ВЕСНА", "ЛЕТО"}   -- string.upper is ASCII only

-- wildlife.js goal label (state.fish / state.game)
local function huntGoal(fish, game)
    if fish > 0 and game > 0 then return "Охота завершена" end
    if fish > 0 then return "Догоните зайца или оленя" end
    if game > 0 then return "Поймайте лосося" end
    return "Добудьте рыбу и дичь"
end

-- The den line of seasons.js / den.js (stage 2 HUD values: den_stage 0 none .. 4 home)
local function denLine(s)
    local stage, dist, pct = s.den_stage or 0, s.den_dist or 0, s.den_pct or 0
    if stage == 0 then return "До зимы нужна берлога", "B: рыть на сухом склоне" end
    if stage == 1 then return "Берлога: копка " .. pct .. "%", "вход " .. dist .. " м · B" end
    if stage == 2 then return "Берлога: сухая трава " .. pct .. "%", dist .. " м · B" end
    if stage == 3 then return "Берлога: подстилка " .. pct .. "%", "вход " .. dist .. " м · B" end
    if (s.winter or 0) == 1 then return "Берлога готова", dist .. " м · B: спать до весны" end
    return "Берлога готова", dist .. " м"
end

-- main.js winterScene(): the weather preview's phases (the pond view)
local phases = {"Поздняя осень", "Первый снег", "Ледостав", "Зима"}
ui.on("weather_play", function() view.send("weather_play", {}) end)
ui.on("weather_exit", function() view.ui_call("taiga_home") end)

local opened = false
local function refresh()
    local s = view.native_snapshot("taiga_survival")
    if not s or not s.season then
        ui.set("hud_shown", false)
        return
    end
    local w = view.native_snapshot("taiga_wildlife") or {}
    local fish, game = s.fish or 0, w.game or 0
    local food = math.max(0, math.min(100, s.food_pct or 0))
    local preview = (s.preview or 0) == 1
    ui.set("hud_preview", preview)
    if preview then
        local at = s.preview_at or 0
        ui.set("hud_preview_label", phases[(s.preview_phase or 0) + 1])
        ui.set("hud_preview_bar", string.format("width:%d%%;", math.floor(at / 10)))
        ui.set("hud_preview_glyph", (s.preview_playing or 0) == 1 and "../icons/wpause.png" or at >= 1000 and "../icons/wreplay.png" or "../icons/wplay.png")
    end
    ui.set("hud_shown", (s.lost or 0) == 0 and not preview)
    ui.set("hud_season", (seasons[s.season] or "") .. "  ·  " .. (s.time_m or 0) .. ":" .. (s.time_s10 or 0) .. (s.time_s1 or 0))
    ui.set("hud_urgent", (s.time_urgent or 0) == 1)
    ui.set("hud_food", food .. "%")
    ui.set("hud_food_bar", string.format("width:%d%%;", food))
    ui.set("hud_hungry", (s.food_low or 0) == 1)
    ui.set("hud_fish", fish)
    ui.set("hud_game", game)
    ui.set("hud_goal", huntGoal(fish, game))
    local line, hint = denLine(s)
    ui.set("hud_den", line)
    ui.set("hud_den_hint", hint)
    ui.set("hud_sleeping", (s.sleeping or 0) == 1)
    -- seasons.js: the "Зимняя спячка" veil over the whole screen, in over .5 s, out over the last .37 s of cal.sleep
    local t = (s.sleep_ms or 0) / 1000
    local veil = t > 0 and math.max(0, math.min(1, (3.1 - t) * 2, t * 2.7)) or 0
    ui.set("hud_veil", veil > 0)
    ui.set("hud_veil_style", string.format("opacity:%.3f;", veil))
    if not opened then
        opened = true
        ui.open("taiga")
    end
end

-- every key the document binds is set before it opens
ui.set("hud_shown", false)
for _, k in ipairs({"hud_season", "hud_food", "hud_food_bar", "hud_goal", "hud_den", "hud_den_hint"}) do ui.set(k, "") end
for _, k in ipairs({"hud_urgent", "hud_hungry", "hud_sleeping", "hud_veil"}) do ui.set(k, false) end
ui.set("hud_veil_style", "opacity:0;")
ui.set("hud_preview", false)
ui.set("hud_preview_label", "")
ui.set("hud_preview_bar", "width:0%;")
ui.set("hud_preview_glyph", "../icons/wpause.png")
ui.set("hud_fish", 0)
ui.set("hud_game", 0)

view.on_frame(refresh)

-- Touch buttons (game.json topDown.buttons, drawn by the engine on touch screens): journal.js show() hides #interact,
-- #swat and #familyCall unless they apply; taiga_family's snapshot says which do (touch.act / swat / call).
local touchShown = {}
view.on_frame(function()
  local fam = view.native_snapshot("taiga_family") or {}
  local t = fam.touch or {}
  for _, id in ipairs({"act", "swat", "call"}) do
    local on = t[id] == true
    if touchShown[id] ~= on then
      touchShown[id] = on
      view.control_button(id, on)
    end
  end
end)
