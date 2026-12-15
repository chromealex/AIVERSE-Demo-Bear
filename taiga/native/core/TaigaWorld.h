// Shared helpers of the Тайга native modules: the world frame, the bear lookup and the shared C++ world.
// The map is generated from tools/aiverse/reference/world.js (tools/aiverse/make_map.mjs): 800 x 800 cells, map cell (cx, cz) is original
// world metres (kOriginX + cx, kOriginZ + cz); 1 cell = 1 m, heights in metres. The bear starts at world (0, 0).
// Forest objects and the bear's controller are ECS components (Components.h); taiga::terrain(sim) gives the terrain
// queries of tools/aiverse/reference/world.js in world metres (geo::World::ground / footing / clearance, geo::bankDistance, ...).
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

// No trigger variables between modules (Components.h). The game's keys (main.js `actions`) are InputFlow actions
// Taiga* (taiga/input/actions.json); each owner module maps its keys to its own command in game.json
// topDown.moduleActions: stage 3 swat / interact / call, stage 2 build (den, B), stage 4 labor / plan / town / journal /
// expeditions / track.

// The terrain of tools/aiverse/reference/world.js (ground surface, frost, snow, river surge) and the obstacle index the bear collides
// with, derived from the seeded generator and the forest entities (Components.h). Held by an ECS resource (copies share it: single-player, no
// rollback); never saved: taiga_core rebuilds it from the entities after a load (stamp differs from its NativeState
// "tick"). Other modules read the terrain through taiga::terrain(sim) and find forest objects as entities.
struct Terrain {
    geo::World world;
    int64_t stamp = -1;
    uint64_t serial = 0;   // Simulation::stateRestoreSerial() it was built for (a load changes it)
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

// The player's bear: the first unit of the hero type owned by player 1.
inline Entity findBear(aiverse::game::GameCore& game, aiverse::Simulation& sim, const std::string& type = "bear") {
    const int id = game.rules().findType(type);
    if (id < 0) return aiverse::kNullEntity;
    const auto units = game.unitsOf(sim, 1, id);
    return units.empty() ? aiverse::kNullEntity : units.front();
}

}  // namespace taiga
