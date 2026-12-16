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
    ui.set("hud_shown", (s.lost or 0) == 0)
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
    if not opened then
        opened = true
        ui.open("taiga")
    end
end

-- every key the document binds is set before it opens
ui.set("hud_shown", false)
for _, k in ipairs({"hud_season", "hud_food", "hud_food_bar", "hud_goal", "hud_den", "hud_den_hint"}) do ui.set(k, "") end
for _, k in ipairs({"hud_urgent", "hud_hungry", "hud_sleeping"}) do ui.set(k, false) end
ui.set("hud_fish", 0)
ui.set("hud_game", 0)

view.on_frame(refresh)
