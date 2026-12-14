// Engine side of the stage 4 modules: the bear in original world metres, the ground, the shore and the static
// obstacles around a point, read from GameCore. Read-only helpers (no state); call them from tick / commands only.
#pragma once
#include "../core/TaigaWorld.h"
#include "TaigaMath.h"
#include "engine/game/Components.h"
#include "engine/game/GameCore.h"
#include "engine/sim/CommonComponents.h"
#include <array>
#include <string>

namespace taiga::site {

using aiverse::Real;
using aiverse::Vec3;
using aiverse::operator""_fx;

// The map frame of taiga_core: map cell = original world metres - origin (TaigaWorld.h).
struct Frame {
    Real originX{}, originZ{};
    static Frame of(aiverse::game::GameCore& game) {
        Frame f;
        if (const auto cfg = game.native().loadedConfiguration("taiga_core")) {
            f.originX = cfg->getFx("originX", Real{});
            f.originZ = cfg->getFx("originZ", Real{});
        }
        return f;
    }
    Vec3 toMap(Real x, Real z) const { return {x - originX, Real{}, z - originZ}; }
    m::P toWorld(Vec3 p) const { return {p.x + originX, p.z + originZ}; }
};

// Water line of docs/world.js (`water`): cells below it are river and lakes in the generated map.
inline Real waterLevel() { return m::k(.48); }

// Shore distance in metres, negative in water. Until taiga_survival's TaigaWater (the shared, baked shore) is
// merged, this estimates it from the heightfield: the generated banks rise about 0.96 m over ~5 m from the water
// line (world.js elevation, `shore`), so (ground - water) * 5 is a fair distance near the shore and saturates away
// from it. Replace the body with TaigaWater's bankMm once both branches meet.
inline Real bank(aiverse::game::GameCore& game, aiverse::Simulation& sim, const Frame& f, Real x, Real z) {
    const Real g = game.groundHeight(sim, f.toMap(x, z));
    return m::clamp((g - waterLevel()) * 5_fx, -m::num(20), m::num(20));
}
inline Real ground(aiverse::game::GameCore& game, aiverse::Simulation& sim, const Frame& f, Real x, Real z) {
    return game.groundHeight(sim, f.toMap(x, z));
}

// Trunk / stone radii of the static obstacles (rules types of the generated map), metres.
struct Obstacle { const char* type; double radius; double half; };  // half > 0: a capsule along the unit's facing (logs)
inline const std::array<Obstacle, 7>& obstacles() {
    static const std::array<Obstacle, 7> o{{{"pine_young", .14, 0}, {"pine", .24, 0}, {"pine_tall", .36, 0}, {"birch", .13, 0},
                                            {"rock", .5, 0}, {"boulder", 1.25, 0}, {"log", .26, 1.6}}};
    return o;
}
// Distance from (x, z) to the nearest obstacle edge within `reach` metres (reach when there is none).
inline Real clearance(aiverse::game::GameCore& game, aiverse::Simulation& sim, const Frame& f, Real x, Real z, Real reach = 4_fx) {
    std::array<int, 7> ids{};
    for (size_t i = 0; i < ids.size(); ++i) ids[i] = game.rules().findType(obstacles()[i].type);
    const Vec3 at = f.toMap(x, z);
    Real best = reach;
    auto& world = sim.world();
    game.state(sim).hash.query(at, reach + 2_fx, [&](aiverse::Entity e) {
        const auto* u = world.tryGet<aiverse::game::Unit>(e);
        const auto* t = world.tryGet<aiverse::Transform>(e);
        if (!u || !t) return;
        for (size_t i = 0; i < ids.size(); ++i) {
            if (ids[i] < 0 || u->type != uint16_t(ids[i])) continue;
            Real dx = at.x - t->pos.x, dz = at.z - t->pos.z;
            if (obstacles()[i].half > 0) {
                const Real half = m::k(obstacles()[i].half);
                const Real p = m::clamp(dx * u->facing.x + dz * u->facing.z, -half, half);
                dx = dx - u->facing.x * p; dz = dz - u->facing.z * p;
            }
            best = m::min(best, m::hypot(dx, dz) - m::k(obstacles()[i].radius));
        }
    });
    return best;
}

}  // namespace taiga::site
