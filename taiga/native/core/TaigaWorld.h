// Shared helpers of the Тайга native modules: the world frame, the bear lookup and the shared C++ world.
// The map is generated from docs/world.js (tools/aiverse/make_map.mjs): 800 x 800 cells, map cell (cx, cz) is original
// world metres (kOriginX + cx, kOriginZ + cz); 1 cell = 1 m, heights in metres. The bear starts at world (0, 0).
// Forest objects and the bear's controller are ECS components (Components.h); taiga::terrain(sim) gives the terrain
// queries of docs/world.js in world metres (geo::World::ground / footing / clearance, geo::bankDistance, ...).
#pragma once
#include "Bear.h"
#include "World.h"
#include "Components.h"
#include <map>
#include "engine/game/GameCore.h"
#include "engine/game/Native.h"
#include <cmath>
#include <memory>
#include <string>

namespace taiga {

using aiverse::Entity;
using aiverse::Real;
using aiverse::Vec3;

// world metres of map cell corner (0, 0): map metres = world metres - origin
inline constexpr double kOriginX = -400, kOriginZ = -400;
inline constexpr int kMapSize = 800;

// Values written by taiga_core into its NativeState.
inline constexpr const char* kStateBear = "bear";          // Entity::packed() of the bear (kNullEntity.packed() before it exists)

// ---- trigger variables written by taiga_core (game.state(sim).trig.vars; HUD {var:NAME})
inline constexpr const char* kVarBearX = "bear_x";         // original world metres, every second (HUD)
inline constexpr const char* kVarBearZ = "bear_z";
inline constexpr const char* kVarClimb = "taiga_climb";        // 0 walking, 1 tree, 2 over a rock / log, 3 jump
inline constexpr const char* kVarClimbX = "taiga_climb_x";     // the obstacle of the climb, map metres
inline constexpr const char* kVarClimbZ = "taiga_climb_z";
inline constexpr const char* kVarClimbR = "taiga_climb_r";     // its radius, metres
inline constexpr const char* kVarClimbRise = "taiga_climb_rise";   // tree: metres climbed above the rear-up (a.rise)
inline constexpr const char* kVarBearY = "taiga_bear_y";       // the bear's body height, metres (p.y)
inline constexpr const char* kVarBearSpeed = "taiga_bear_speed";   // p.speed, m/s (signed)
inline constexpr const char* kVarBearRun = "taiga_bear_run";   // p.run 0..1 (gallop share)
inline constexpr const char* kVarSnaps = "taiga_snaps";        // thin trees broken in total (p.snaps)
// ---- read by taiga_core (written by other modules)
inline constexpr const char* kVarHunting = "taiga_hunting";    // 1: input frozen (stage 3)
inline constexpr const char* kVarGesture = "taiga_gesture";    // 1: input frozen (gestures)
inline constexpr const char* kVarMeal = "taiga_meal";          // > 0.32: input frozen (eating, stage 2)
inline constexpr const char* kVarBusy = "taiga_busy";          // 1: input frozen (a building job runs, stage 4)
inline constexpr const char* kVarPlanning = "taiga_planning";  // 1: the bear is not updated (planning panel open, stage 4)
inline constexpr const char* kVarWorking = "taiga_working";    // 1: p.working (digging / building)
inline constexpr const char* kVarSignal = "taiga_signal";      // 1: p.signal (calling the cubs)
inline constexpr const char* kVarSurge = "taiga_surge";        // flood surge of the river, metres (stage 2)
inline constexpr const char* kVarCold = "taiga_cold";          // frost 0..1 (world.setFrost)
inline constexpr const char* kVarSnow = "taiga_snow";          // snow pack 0..1
inline constexpr const char* kVarOldAge = "taiga_old_age";     // p.oldAge 0..1: slower sprint
inline constexpr const char* kVarSwimming = "taiga_skill_swimming";   // p.swimming: skill level

// The game's keys (main.js `actions`): InputFlow actions Taiga* (taiga/input/actions.json) reach taiga_core as its
// command 32768 with param = index here (game.json topDown.moduleActions); taiga_core sets the mailbox variable
// "taiga_key_<name>" to 1 and the module that owns the action consumes it (reads, then resets it to 0).
inline constexpr const char* kKeys[] = {"swat", "interact", "call", "build", "labor", "plan", "town", "journal", "expeditions", "track"};
inline constexpr int kKeyCount = 10;
inline std::string keyVar(const char* name) { return std::string("taiga_key_") + name; }

// The terrain of docs/world.js (ground surface, frost, snow, river surge) and the obstacle index the bear collides
// with, derived from the seeded generator and the forest entities (Components.h). Held by an ECS resource (copies share it: single-player, no
// rollback); never saved: taiga_core rebuilds it from the entities after a load (stamp differs from its NativeState
// "tick"). Other modules read the terrain through taiga::terrain(sim) and find forest objects as entities.
struct Terrain {
    geo::World world;
    int64_t stamp = -1;
    // after a rebuild: forest entities whose patch is not generated yet, by position key (taiga_core)
    std::map<std::pair<int64_t, int64_t>, uint64_t> byPos;
};
struct TerrainHandle { std::shared_ptr<Terrain> t; };
inline geo::World* terrain(aiverse::Simulation& sim) {
    auto* h = sim.world().resource<TerrainHandle>();
    return h && h->t ? &h->t->world : nullptr;
}

inline double toMapX(double worldX) { return worldX - kOriginX; }
inline double toMapZ(double worldZ) { return worldZ - kOriginZ; }
inline double toWorldX(double mapX) { return mapX + kOriginX; }
inline double toWorldZ(double mapZ) { return mapZ + kOriginZ; }
inline Real real(double v) { return aiverse::fromQ16(int64_t(std::llround(v * 65536.0))); }

// world.js yaw (forward = (cos yaw, -sin yaw)) <-> engine Transform::yaw in turns (0 = +Z, 0.25 = +X)
inline double yawToTurns(double yaw) { double t = (yaw + geo::kPi / 2) / (2 * geo::kPi); t -= std::floor(t); return t; }
inline double turnsToYaw(double turns) { return turns * 2 * geo::kPi - geo::kPi / 2; }

// Trigger variable (a missing variable reads as 0).
inline double var(aiverse::game::GameCore& game, aiverse::Simulation& sim, const char* name) {
    const auto& vars = game.state(sim).trig.vars;
    const auto it = vars.find(name);
    return it == vars.end() ? 0.0 : it->second.toDouble();
}

// The player's bear: the first unit of the hero type owned by player 1.
inline Entity findBear(aiverse::game::GameCore& game, aiverse::Simulation& sim, const std::string& type = "bear") {
    const int id = game.rules().findType(type);
    if (id < 0) return aiverse::kNullEntity;
    const auto units = game.unitsOf(sim, 1, id);
    return units.empty() ? aiverse::kNullEntity : units.front();
}

}  // namespace taiga
