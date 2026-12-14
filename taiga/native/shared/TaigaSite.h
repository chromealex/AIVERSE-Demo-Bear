// Engine side of the stage 4 modules: the bear in original world metres, the ground, the shore and the static
// obstacles around a point, read from GameCore. Read-only helpers (no state); call them from tick / commands only.
#pragma once
#include "../core/TaigaWorld.h"
#include "TaigaMath.h"
#include "engine/game/Components.h"
#include "engine/game/GameCore.h"
#include "engine/sim/CommonComponents.h"
#include <algorithm>
#include <string>

namespace taiga::site {

using aiverse::Real;
using aiverse::Vec3;
using aiverse::operator""_fx;

// The map frame of taiga_core: map cell = original world metres - origin (TaigaWorld.h).
struct Frame {
    Real originX{}, originZ{};
    static Frame of(aiverse::game::GameCore&) { return {taiga::real(taiga::kOriginX), taiga::real(taiga::kOriginZ)}; }
    Vec3 toMap(Real x, Real z) const { return {x - originX, Real{}, z - originZ}; }
    m::P toWorld(Vec3 p) const { return {p.x + originX, p.z + originZ}; }
};

// The shared C++ world of taiga_core (port of docs/world.js); null before taiga_core set it up.
inline taiga::geo::World* world(aiverse::Simulation& sim) {
    auto* rt = taiga::runtime(sim);
    return rt ? &rt->world : nullptr;
}

// Shore distance in metres (docs/world.js bankDistance): positive on land, negative in water.
inline Real bank(aiverse::game::GameCore&, aiverse::Simulation&, const Frame&, Real x, Real z) {
    return taiga::real(taiga::geo::bankDistance(x.toDouble(), z.toDouble()));
}
// Ground height (world.ground: terrain with stamped structures and snow), metres.
inline Real ground(aiverse::game::GameCore& game, aiverse::Simulation& sim, const Frame& f, Real x, Real z) {
    if (auto* w = world(sim)) return taiga::real(w->ground(x.toDouble(), z.toDouble()));
    return game.groundHeight(sim, f.toMap(x, z));
}

// Which blocks of world.near count as obstacles.
enum class Blocks { All, NoStructures, NoStumps };
// Distance from (x, z) to the nearest obstacle edge of world.near (capped at `reach`): trunks, rocks, logs as
// capsules, stumps, fallen trees, the den and finished structures, as in the JS checks.
inline Real clearance(aiverse::game::GameCore&, aiverse::Simulation& sim, const Frame&, Real x, Real z, Real reach = 4_fx,
                      Blocks which = Blocks::All) {
    auto* w = world(sim);
    if (!w) return reach;
    const double px = x.toDouble(), pz = z.toDouble();
    double best = reach.toDouble();
    for (const taiga::geo::Block* ob : w->near(px, pz)) {
        if (which == Blocks::NoStructures && ob->kind == taiga::geo::Kind::Structure) continue;
        if (which == Blocks::NoStumps && ob->kind == taiga::geo::Kind::Stump) continue;
        best = std::min(best, taiga::geo::distance(*ob, px, pz));
    }
    return taiga::real(best);
}

}  // namespace taiga::site
