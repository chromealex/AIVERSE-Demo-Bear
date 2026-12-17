-- Client UI Lua of Тайга (runs once at start). The old three.js save: the web shell's taiga-legacy plugin reads it
-- from the browser (tools/aiverse/web/taiga-legacy.js); the view script asks for it with view.ui_call("taiga_legacy")
-- and sends it into the match. Other platforms have no such plugin: the call fails and nothing is imported.
local legacy = {status = "wait"}
plugins.call("taiga-legacy", "read", {}, function(ok, data)
    if type(data) == "string" and data ~= "" and data ~= "null" then data = game.decode(data) end
    if ok and type(data) == "table" and type(data.text) == "string" then legacy = {status = "ready", text = data.text}
    else legacy = {status = "none"} end
end)
function taiga_legacy() return legacy.status, legacy.text end
function taiga_legacy_done()
    legacy = {status = "none"}
    plugins.call("taiga-legacy", "done", {}, function() end)
end

-- The weather preview's "В игру" (scripts/view/hud.lua, view.ui_call): the ordinary game, as the old page's link to ./
function taiga_home() game.start(1) end
