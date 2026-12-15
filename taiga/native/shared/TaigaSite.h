// Engine side of the stage 4 modules: the bear in original world metres, the ground, the shore and the static
// obstacles around a point, read from GameCore. Read-only helpers (no state); call them from tick / commands only.
#pragma once
#include "../core/TaigaWorld.h"
#include "TaigaMath.h"
#include "engine/game/ColliderShape.h"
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

// The shared C++ world of taiga_core (port of tools/aiverse/reference/world.js); null before taiga_core set it up.
inline taiga::geo::World* world(aiverse::Simulation& sim) {
    return taiga::terrain(sim);
}

// Shore distance in metres (tools/aiverse/reference/world.js bankDistance): positive on land, negative in water.
inline Real bank(aiverse::game::GameCore&, aiverse::Simulation&, const Frame&, Real x, Real z) {
    return taiga::real(taiga::geo::bankDistance(x.toDouble(), z.toDouble()));
}
// Ground height (world.ground: terrain with stamped structures and snow), metres.
inline Real ground(aiverse::game::GameCore& game, aiverse::Simulation& sim, const Frame& f, Real x, Real z) {
    if (auto* w = world(sim)) return taiga::real(w->ground(x.toDouble(), z.toDouble()));
    return game.groundHeight(sim, f.toMap(x, z));
}

// Which obstacles count.
enum class Blocks { All, NoStructures, NoStumps };
// Distance from (x, z) to the nearest obstacle edge (capped at `reach`), as in the JS checks: entities with the
// engine's ColliderShape (trunks, rocks, stumps, logs and fallen trees of taiga_core, finished camp buildings) found
// through the unit hash, plus the den and cliffs of the shared world, which are no entities.
inline Real clearance(aiverse::game::GameCore& game, aiverse::Simulation& sim, const Frame& f, Real x, Real z, Real reach = 4_fx,
                      Blocks which = Blocks::All) {
    Real best = reach;
    const auto& w = sim.world();
    const int stump = game.rules().findType("stump");
    static constexpr int kMaxExtent = 14;   // longest shape: a fallen pine (half length + radius)
    aiverse::game::forEachColliderNear(w, game.state(sim).hash, f.toMap(x, z), reach, aiverse::Real::fromInt(kMaxExtent), 0xFF,
        [&](aiverse::Entity e, const aiverse::game::ColliderShape&, const aiverse::Transform&, aiverse::Real gap) {
            const auto* u = w.tryGetConst<aiverse::game::Unit>(e);
            if (!u || u->hp <= aiverse::Real{}) return;
            if (which == Blocks::NoStumps && int(u->type) == stump) return;
            const auto* own = w.tryGetConst<aiverse::Owner>(e);
            if (which == Blocks::NoStructures && own && own->player != 0) return;   // the camp's buildings (player 1)
            best = aiverse::fxMin(best, gap);
        });
    if (auto* g = world(sim)) {
        const double px = x.toDouble(), pz = z.toDouble();
        for (const taiga::geo::Block* ob : g->near(px, pz))
            if (ob->kind == taiga::geo::Kind::Den || ob->kind == taiga::geo::Kind::Cliff)
                best = aiverse::fxMin(best, taiga::real(taiga::geo::distance(*ob, px, pz)));
    }
    return best;
}

}  // namespace taiga::site
