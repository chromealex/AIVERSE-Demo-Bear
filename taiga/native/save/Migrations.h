// Versioned saves of the stage 4 modules, on the engine's save-migrations package (aiverselib/gameplay/Saves.h).
//
// 1. NativeState schemas. taiga_construction and taiga_journeys keep "schema" in their NativeState. The engine saves
//    and restores that state with the match (Simulation::serialize) and refuses a save made by another module VERSION,
//    so a schema change must (a) raise the module VERSION and (b) add a Migration step here; adoptState (desktop hot
//    reload) and the legacy import run the same steps. Steps never touch the live state on failure.
// 2. Legacy import. The three.js game keeps one JSON snapshot in localStorage "taiga.dynasty.1" (docs/dynasty.js save:
//    {life, camp, stats, player}). importLegacy() turns its camp (life.settlement), expeditions (life.atlas) and skills
//    (life.practice) into the two NativeStates, through numbered legacy versions:
//      v0  saves from before staged deliveries (lots without "paid": costs were deducted at placement)
//      v1  docs/ as published (the format dynasty.js writes today)
//      v2  normalized for AIVERSE: dens and unknown kinds dropped (the den is taiga_survival's), values clamped
#pragma once
#include "../construction/Settlement.h"
#include "../journeys/Persist.h"
#include "engine/data/Json.h"
#include <aiverselib/gameplay/Saves.h>
#include <optional>
#include <string>

namespace taiga::save {

using aiverse::Json;
using aiverse::Real;
namespace g = aiverse::lib::gameplay;

// ---- 1. NativeState schema steps (none yet: schema 1 is the first AIVERSE layout).
inline const std::vector<g::Migration<aiverse::game::NativeState>>& constructionSteps() {
    static const std::vector<g::Migration<aiverse::game::NativeState>> steps{};
    return steps;
}
inline const std::vector<g::Migration<aiverse::game::NativeState>>& journeysSteps() {
    static const std::vector<g::Migration<aiverse::game::NativeState>> steps{};
    return steps;
}
// Brings `state` to `target`; false (state unchanged) when no path exists or a step fails.
inline bool upgrade(aiverse::game::NativeState& state, int64_t target, const std::vector<g::Migration<aiverse::game::NativeState>>& steps) {
    int64_t version = state.values.count("schema") ? state.values.at("schema") : 1;
    if (version == target) return true;
    const auto d = g::migrate(state, version, target, std::span<const g::Migration<aiverse::game::NativeState>>(steps));
    if (!d) return false;
    state.values["schema"] = version;
    return true;
}

// ---- 2. legacy import
struct Legacy {
    Json settlement;   // life.settlement (may be null)
    Json atlas;        // life.atlas
    Json practice;     // life.practice
};
inline int64_t legacyVersion(const Legacy& l) {
    for (const auto& a : l.settlement["lots"].items()) if (!a.has("paid") && !a.getBool("shared")) return 0;
    return 1;
}
inline const std::vector<g::Migration<Legacy>>& legacySteps() {
    static const std::vector<g::Migration<Legacy>> steps{
        {0, 1, [](Legacy& l) {  // building.js: "Prior saves deducted costs at placement. Only new orders start unpaid."
             if (!l.settlement.isObject()) return true;
             Json s = l.settlement;
             for (auto& [key, value] : s.membersMut()) {
                 if (key != "lots") continue;
                 for (auto& lot : value.itemsMut())
                     if (lot.isObject() && !lot.has("paid") && !lot.getBool("shared")) lot.set("paid", Json::fromBool(true));
             }
             l.settlement = s;
             return true;
         }},
        {1, 2, [](Legacy& l) {
             if (!l.settlement.isObject()) return true;
             Json lots = Json::array();
             for (const auto& lot : l.settlement["lots"].items()) {
                 if (!lot.isObject()) continue;
                 if (!build::kindOf(lot.getStr("kind"))) continue;        // den, unknown kinds
                 lots.push(lot);
             }
             Json s = l.settlement;
             s.set("lots", lots);
             l.settlement = s;
             return true;
         }},
    };
    return steps;
}

struct Imported {
    aiverse::game::NativeState construction, journeys;
};
inline Real num(const Json& j, Real def = {}) { return j.isNumber() ? j.fx(def) : def; }

// life = the "life" object of a dynasty.js snapshot. nullopt when the snapshot can't be migrated.
inline std::optional<Imported> importLegacy(const Json& life) {
    if (!life.isObject()) return std::nullopt;
    Legacy l{life["settlement"], life["atlas"], life["practice"]};
    int64_t version = legacyVersion(l);
    if (!g::migrate(l, version, 2, std::span<const g::Migration<Legacy>>(legacySteps()))) return std::nullopt;

    build::Settlement s;
    if (l.settlement.isObject()) {
        const auto& stock = l.settlement["stock"];
        for (size_t i = 0; i < 3 && i < stock.size(); ++i) s.stock[i] = std::max<int64_t>(0, stock[i].integer(s.stock[i]));
        s.year = life.getInt("winters", 0);
        for (const auto& lot : l.settlement["lots"].items()) {
            build::Lot a;
            a.kind = *build::kindOf(lot.getStr("kind"));
            a.x = num(lot["x"]); a.z = num(lot["z"]); a.y = num(lot["y"]); a.yaw = num(lot["yaw"]);
            a.progress = m::clamp(num(lot["progress"]), Real{}, aiverse::operator""_fx(1));
            a.paid = lot.getBool("paid");
            for (size_t i = 0; i < 3; ++i) a.delivered[i] = lot["delivered"][i].integer(0);
            a.workX = num(lot["work"]["x"], a.x); a.workZ = num(lot["work"]["z"], a.z); a.workYaw = num(lot["work"]["yaw"], a.yaw);
            a.food = m::clamp(num(lot["food"]), Real{}, m::num(40));
            a.shared = lot.getBool("shared");
            s.lots.push_back(a);
        }
        for (const auto& [id, used] : l.settlement["used"].members()) {
            if (!used.boolean(false)) continue;
            const auto comma = id.find(',');
            if (comma == std::string::npos) continue;
            s.used.push_back(build::cellId(std::stoll(id.substr(0, comma)), std::stoll(id.substr(comma + 1))));
        }
        if (const Json& v = l.settlement["village"]; v.isObject()) {   // village.js data.village
            s.village = true; s.villageX = num(v["x"]); s.villageZ = num(v["z"]);
            s.camp.yaw = num(v["yaw"]);
            for (size_t i = 0; i < 3 && i < v["stock"].size(); ++i) s.camp.stock[i] = std::max<int64_t>(0, v["stock"][i].integer(0));
            s.camp.next = int(std::clamp<int64_t>(v.getInt("next", 0), 0, int64_t(build::kVillagePlan.size())));
            s.camp.enabled = v.getBool("enabled", true);
        }
    }
    trips::Journeys j;
    for (int k = 0; k < skills::kSkills; ++k)
        j.skills.practice[size_t(k)] = m::clamp(num(l.practice[skills::defs()[size_t(k)].id]), Real{}, m::num(400));
    if (l.atlas.isObject()) {
        for (int t = 0; t < trips::kTrails; ++t) j.atlas.counts[size_t(t)] = std::max<int64_t>(0, l.atlas["counts"].getInt(trips::trails()[size_t(t)].id, 0));
        for (const auto& site : l.atlas["sites"].items()) {
            for (int t = 0; t < trips::kTrails; ++t)
                if (site.getStr("kind") == trips::trails()[size_t(t)].id && j.atlas.sites.size() < 24)
                    j.atlas.sites.push_back({t, num(site["x"]), num(site["z"])});
        }
        // An unfinished trip is not carried over: its route state depends on the old animal and checkpoints.
    }
    Imported out;
    build::write(s, out.construction);
    out.construction.values["unitsDirty"] = 1;
    out.construction.values["nodesCell"] = INT64_MIN;
    trips::write(j, out.journeys);
    return out;
}

}  // namespace taiga::save
