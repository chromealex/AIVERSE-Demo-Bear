// Shared helpers of the Тайга native modules: the world frame and the bear lookup.
// The map is generated from docs/world.js (tools/aiverse/make_map.mjs): map cell (cx, cz) is original world
// metres (originX + cx, originZ + cz); 1 cell = 1 m, heights in metres. Modules of later stages include this header
// to reuse the original formulas (rivers, banks, season tables) in world metres.
#pragma once
#include "engine/game/GameCore.h"
#include "engine/game/Native.h"
#include <string>

namespace taiga {

using aiverse::Entity;
using aiverse::Real;
using aiverse::Vec3;

// Values written by taiga_core into its NativeState (read them with the module's state or the HUD vars).
inline constexpr const char* kStateBear = "bear";          // Entity::packed() of the bear (kNullEntity.packed() before it exists)
inline constexpr const char* kStateOriginX = "originX";    // q16 metres
inline constexpr const char* kStateOriginZ = "originZ";

// HUD / trigger variables set by taiga_core every second ({var:bear_x} in a HUD document).
inline constexpr const char* kVarBearX = "bear_x";         // original world metres
inline constexpr const char* kVarBearZ = "bear_z";

// The player's bear: the first unit of the hero type owned by player 1.
inline Entity findBear(aiverse::game::GameCore& game, aiverse::Simulation& sim, const std::string& type = "bear") {
    const int id = game.rules().findType(type);
    if (id < 0) return aiverse::kNullEntity;
    const auto units = game.unitsOf(sim, 1, id);
    return units.empty() ? aiverse::kNullEntity : units.front();
}

}  // namespace taiga
