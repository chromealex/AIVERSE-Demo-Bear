// The bear as the player's top-down hero, seen from the stage 4 modules: its ability buttons (game.json
// topDown.buttons → InputFlow DirectControlAbility<i> → the hero ability → kEvAbility of this tick), the stick it is
// steered with (DirectControlPilot.input), and placing it by hand while a job or the planning panel holds it
// (the original's p.x / p.z / p.yaw writes in building.js and construction.js).
#pragma once
#include "TaigaMath.h"
#include "TaigaSite.h"
#include "engine/game/Components.h"
#include "engine/game/DirectControl.h"
#include "engine/game/GameCore.h"
#include <cmath>
#include <string>

namespace taiga::hero {

using aiverse::Real;
using aiverse::Vec3;

// Index of ability `id` in the bear type's abilities (-1 when the rules have no such button).
inline int ability(aiverse::game::GameCore& game, const char* id, const char* type = "bear") {
    const int t = game.rules().findType(type);
    if (t < 0) return -1;
    const auto& list = game.rules().types[size_t(t)].abilities;
    for (size_t i = 0; i < list.size(); ++i) if (list[i].id == id) return int(i);
    return -1;
}
// Was ability `index` of `bear` cast this tick (its button pressed)?
inline bool pressed(const aiverse::Simulation& sim, aiverse::Entity bear, int index) {
    if (index < 0) return false;
    for (const auto& e : sim.events())
        if (e.type == aiverse::game::kEvAbility && e.a == bear && e.value == index) return true;
    return false;
}
// The stick of player 1 (empty input when the game has no direct control).
inline aiverse::direct_control::Input stick(aiverse::Simulation& sim, uint8_t player = 1) {
    const auto* st = sim.world().resourceConst<aiverse::game::DirectControlStore>();
    if (!st || player >= st->pilots.size()) return {};
    return st->pilots[player].input;
}
// Stick direction in original world metres per unit magnitude (screen-relative: the camera has yaw 0).
inline m::P stickDirection(const aiverse::direct_control::Input& in) {
    const Real t = aiverse::fromQ16(int64_t(in.moveAngle & 0xFFFF));
    const Real mag = Real::fromRatio(in.moveMag, aiverse::direct_control::kMagMax);
    return {aiverse::fxSinTurns(t) * mag, aiverse::fxCosTurns(t) * mag};
}
// Put the bear at (x, z) world metres facing `yaw` radians; `glide` keeps the previous position for interpolation.
inline void place(aiverse::game::GameCore& game, aiverse::Simulation& sim, const site::Frame& f, aiverse::Entity bear, Real x, Real z, Real yaw, bool glide) {
    auto* t = sim.world().tryGet<aiverse::Transform>(bear);
    if (!t) return;
    const Vec3 before = t->pos;
    Vec3 at = f.toMap(x, z);
    at.y = game.groundHeight(sim, at);
    if (auto* rt = taiga::runtime(sim)) {
        // building.js writes p.x / p.z / p.yaw of the controller (p.aligning: the feet shuffle in place)
        auto& p = rt->bear.p;
        const double nx = x.toDouble(), nz = z.toDouble();
        p.phase += std::hypot(nx - p.x, nz - p.z) / 1.247;
        p.x = nx; p.z = nz; p.yaw = yaw.toDouble(); p.aligning = true;
        p.y = rt->world.footing(nx, nz);
        at.y = taiga::real(p.y);
        rt->lastX = at.x.toDouble(); rt->lastZ = at.z.toDouble();
        if (auto* pose = sim.world().tryGet<aiverse::game::AuthoredPose>(bear)) { pose->hasY = true; pose->y = at.y; }
    }
    t->pos = at;
    t->prevPos = glide ? before : at;
    const Real turns = m::engineYawFromRadians(yaw);
    t->yaw = turns;
    if (auto* u = sim.world().tryGet<aiverse::game::Unit>(bear)) u->facing = {aiverse::fxSinTurns(turns), Real{}, aiverse::fxCosTurns(turns)};
    if (auto* st = sim.world().resource<aiverse::game::DirectControlStore>())
        for (auto& p : st->pilots) if (p.hero == bear) p.vel = {};
}

}  // namespace taiga::hero
