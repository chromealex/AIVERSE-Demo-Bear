// steer::Ground over the Тайга world: footing heights, river banks and floods from the terrain (taiga::terrain(sim)),
// and the trunks, rocks, logs and stumps around a point from the forest entities (the engine's game::ColliderShape on
// units of the forest types, found with game::forEachColliderNear through the unit hash). Map metres throughout.
#pragma once
#include "Steer.h"
#include "../core/TaigaWorld.h"
#include "../core/Components.h"
#include "engine/game/ColliderShape.h"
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

// The forest unit types of taiga_core (TaigaCore.cpp kTypes), resolved once per lookup site.
struct ForestTypes {
    int trees[4] = {-1, -1, -1, -1};
    int rock = -1, boulder = -1, log = -1, stump = -1;
    explicit ForestTypes(aiverse::game::GameCore& game) {
        const char* names[4] = {"pine_young", "pine", "pine_tall", "birch"};
        for (int i = 0; i < 4; i++) trees[i] = game.rules().findType(names[i]);
        rock = game.rules().findType("rock"); boulder = game.rules().findType("boulder");
        log = game.rules().findType("log"); stump = game.rules().findType("stump");
    }
    bool tree(int t) const { return t >= 0 && (t == trees[0] || t == trees[1] || t == trees[2] || t == trees[3]); }
    bool forest(int t) const { return tree(t) || (t >= 0 && (t == rock || t == boulder || t == log || t == stump)); }
    // world.js tree: collision radius = trunk width * 1.14
    static steer::Fixed width(const aiverse::game::ColliderShape& c) { return c.radius * steer::Fixed::fromInt(100) / steer::Fixed::fromInt(114); }
};
// Furthest a forest shape reaches from its entity (logs: half length up to 2.45 m + radius .38).
inline const aiverse::Real kForestExtent = aiverse::Real::fromInt(3);

class MapGround final : public steer::Ground {
public:
    MapGround(aiverse::game::GameCore& game, aiverse::Simulation& sim, const aiverse::game::NativeState& state)
        : game_(game), sim_(sim), rt_(terrain(sim)), types_(game), w_(int(state.values.at("gWidth"))), h_(int(state.values.at("gHeight"))) {}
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
        aiverse::game::forEachColliderNear(sim_.world(), gs->hash, aiverse::Vec3{p.x, {}, p.y}, steer::Fixed::fromInt(4), kForestExtent, 0xFF,
            [&](aiverse::Entity e, const aiverse::game::ColliderShape& c, const aiverse::Transform& t, aiverse::Real) {
                const auto* u = sim_.world().tryGetConst<aiverse::game::Unit>(e);
                if (!u || u->hp <= aiverse::Real{} || !types_.forest(u->type)) return;
                const steer::V2 at{t.pos.x, t.pos.z};
                if (c.kind == aiverse::game::ColliderShape::Capsule) {
                    // a log: circles one radius apart along its axis (low: animals step over logs)
                    const double half = c.halfLength.toDouble(), r = c.radius.toDouble();
                    const int n = std::max(1, int(std::ceil(half / std::max(r, .2))));
                    for (int k = -n; k <= n; ++k) {
                        const steer::Fixed f = c.halfLength * steer::Fixed::fromInt(k) / steer::Fixed::fromInt(n);
                        out.push_back({at + steer::V2{c.dir.x * f, c.dir.y * f}, c.radius, true});
                    }
                    return;
                }
                steer::Circle o{at, c.radius, u->type == types_.stump};
                if (types_.tree(u->type)) { o.tree = true; o.width = types_.width(c); }
                out.push_back(o);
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
    ForestTypes types_;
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
