// The bear as the player's top-down hero, seen from the stage 4 modules: what holds it (taiga::BearHold), the stick it is
// steered with (DirectControlPilot.input), and placing it by hand while a job or the planning panel holds it
// (the original's p.x / p.z / p.yaw writes in building.js and construction.js).
#pragma once
#include "TaigaMath.h"
#include "TaigaSite.h"
#include "../core/Components.h"
#include "engine/game/Components.h"
#include "engine/game/DirectControl.h"
#include "engine/game/GameCore.h"
#include <cmath>
#include <string>

namespace taiga::hero {

using aiverse::Real;
using aiverse::Vec3;

// taiga::BearHold on the bear (core/Components.h): what this stage tells the controller (busy, planning, working,
// swimming); added on first use.
inline taiga::BearHold& hold(aiverse::Simulation& sim, aiverse::Entity bear) {
    auto& w = sim.world();
    if (!w.has<taiga::BearHold>(bear)) w.add<taiga::BearHold>(bear);
    return w.get<taiga::BearHold>(bear);
}
// The stick of player 1 (empty input when the game has no direct control).
inline aiverse::direct_control::Input stick(aiverse::Simulation& sim, uint8_t player = 1) {
    // pilots are DirectControlPilot components on the seat entities (sideOf / sideCount)
    const auto& w = sim.world();
    if (player >= aiverse::game::sideCount<aiverse::game::DirectControlPilot>(w)) return {};
    return aiverse::game::sideOf<aiverse::game::DirectControlPilot>(w, player).input;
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
    // building.js writes p.x / p.z / p.yaw of the controller: taiga_core takes over a moved Transform (position, yaw)
    if (auto* w = taiga::terrain(sim)) at.y = taiga::real(w->footing(x.toDouble(), z.toDouble()));
    if (auto* pose = sim.world().tryGet<aiverse::game::AuthoredPose>(bear)) { pose->hasY = true; pose->y = at.y; }
    t->pos = at;
    t->prevPos = glide ? before : at;
    const Real turns = m::engineYawFromRadians(yaw);
    t->yaw = turns;
    if (auto* u = sim.world().tryGet<aiverse::game::Unit>(bear)) u->facing = {aiverse::fxSinTurns(turns), Real{}, aiverse::fxCosTurns(turns)};
    auto& w = sim.world();
    for (size_t slot = 0; slot < aiverse::game::sideCount<aiverse::game::DirectControlPilot>(w); ++slot)
        if (auto& p = aiverse::game::sideOf<aiverse::game::DirectControlPilot>(w, slot); p.hero == bear) p.vel = {};
}

}  // namespace taiga::hero
