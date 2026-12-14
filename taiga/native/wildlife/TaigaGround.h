// steer::Ground over the Тайга world: footing heights, river banks and floods from the terrain (taiga::terrain(sim)),
// and the trunks, rocks, logs and stumps around a point from the forest entities (taiga::Obstacle components, found
// through the engine's unit hash). Shapes are in original world metres; the modules and Transforms use map metres.
#pragma once
#include "Steer.h"
#include "../core/TaigaWorld.h"
#include "../core/Components.h"
#include "engine/game/GameCore.h"
#include "engine/game/GameState.h"
#include "engine/game/Native.h"
#include <string>

namespace taiga {

// Map size for the modules' bounds checks (the world itself is unbounded; the heightfield is not).
inline void buildGround(const aiverse::Json& map, aiverse::game::NativeState& state) {
    const auto& size = map["size"];
    state.values["gWidth"] = size.items().at(0).integer(kMapSize);
    state.values["gHeight"] = size.items().at(1).integer(kMapSize);
}

class MapGround final : public steer::Ground {
public:
    MapGround(aiverse::game::GameCore& game, aiverse::Simulation& sim, const aiverse::game::NativeState& state)
        : game_(game), sim_(sim), rt_(terrain(sim)), w_(int(state.values.at("gWidth"))), h_(int(state.values.at("gHeight"))) {}
    steer::Fixed height(steer::V2 p) const override {
        if (!rt_) return game_.groundHeight(sim_, aiverse::Vec3{p.x, {}, p.y});
        return real(rt_->footing(wx(p), wz(p)));
    }
    // dynasty.js: water is bankDistance < .5 or a flooded bank; off the map counts as impassable water.
    bool wet(steer::V2 p) const override {
        if (!inside(p, steer::Fixed{})) return true;
        if (!rt_) return false;
        return geo::bankDistance(wx(p), wz(p)) < .5 || rt_->flooded(wx(p), wz(p));
    }
    void near(steer::V2 p, std::vector<steer::Circle>& out) const override {
        const auto* gs = sim_.world().resourceConst<aiverse::game::GameState>();
        if (!gs) return;
        gs->hash.query(aiverse::Vec3{p.x, {}, p.y}, steer::Fixed::fromInt(4), [&](aiverse::Entity e) {
            const auto* o = sim_.world().tryGetConst<Obstacle>(e);
            const auto* u = sim_.world().tryGetConst<aiverse::game::Unit>(e);
            if (!o || !u || u->hp <= aiverse::Real{}) return;
            const geo::Block* b = &o->shape;
            const steer::V2 at{real(toMapX(b->x)), real(toMapZ(b->z))};
            if (b->kind == geo::Kind::Log) {
                // a capsule along (dx, dz): circles one radius apart (low: animals step over logs)
                const int n = std::max(1, int(std::ceil(b->half / std::max(b->r, .2))));
                for (int k = -n; k <= n; ++k) {
                    const double f = b->half * k / n;
                    out.push_back({{real(toMapX(b->x + b->dx * f)), real(toMapZ(b->z + b->dz * f))}, real(b->r), true});
                }
                return;
            }
            steer::Circle c{at, real(b->r), b->kind == geo::Kind::Stump};
            if (b->kind == geo::Kind::Tree) { c.tree = true; c.width = real(b->width); }
            out.push_back(c);
        });
    }
    bool inside(steer::V2 p, steer::Fixed margin) const {
        return p.x > margin && p.y > margin && p.x < steer::Fixed::fromInt(w_) - margin && p.y < steer::Fixed::fromInt(h_) - margin;
    }

private:
    static double wx(steer::V2 p) { return toWorldX(p.x.toDouble()); }
    static double wz(steer::V2 p) { return toWorldZ(p.y.toDouble()); }
    aiverse::game::GameCore& game_;
    aiverse::Simulation& sim_;
    geo::World* rt_;
    int w_, h_;
};

// Unit helpers shared by the stage 3 modules.
inline aiverse::Entity entityAt(const aiverse::game::NativeState& state, const std::string& key) {
    const auto it = state.values.find(key);
    return it == state.values.end() ? aiverse::kNullEntity : aiverse::Entity::fromPacked(uint64_t(it->second));
}
inline bool unitAlive(aiverse::Simulation& sim, aiverse::Entity e) {
    if (e == aiverse::kNullEntity || !sim.world().alive(e)) return false;
    const auto* u = sim.world().tryGet<aiverse::game::Unit>(e);
    return u && u->hp > aiverse::Real{};
}
// Silent removal (no death effects, no kill credit): the engine's own way to take a unit off the map.
inline void removeUnit(aiverse::Simulation& sim, aiverse::Entity e) {
    if (!unitAlive(sim, e)) return;
    auto& u = sim.world().get<aiverse::game::Unit>(e);
    u.hp = aiverse::Real{};
    u.flags |= aiverse::game::kUnitSilent;
}
// Place a unit kinematically (animals are not ordered around: the modules own their motion).
inline void placeUnit(aiverse::Simulation& sim, aiverse::Entity e, const steer::Body& b) {
    if (auto* t = sim.world().tryGet<aiverse::Transform>(e)) {
        t->prevPos = t->pos;
        t->pos = aiverse::Vec3{b.p.x, b.y, b.p.y};
        t->yaw = b.yaw;
    }
    if (auto* u = sim.world().tryGet<aiverse::game::Unit>(e)) u->facing = aiverse::Vec3{steer::sinTurns(b.yaw), {}, steer::cosTurns(b.yaw)};
}

}  // namespace taiga
