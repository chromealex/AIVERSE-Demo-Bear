// ECS components of the Тайга world, shared by all its native modules. Engine components first: these are only what
// the engine has no component for.
//
// Forest objects (no game component): every tree, rock and log of the seeded forest is an entity spawned by taiga_core
// when the bear first comes near its patch: a unit of a forest type (pine_young / pine / pine_tall / birch / rock /
// boulder / log / stump, owner 0) with the engine's Transform, Unit (facing), AuthoredPose (height, tilt, size) and
// game::ColliderShape (engine/game/ColliderShape.h: trunk / rock / stump circle, log capsule, with height). Drawn and
// hashed by the engine like any unit; other modules find them with game::forEachColliderNear / nearestColliderGap on
// game.state(sim).hash. A broken tree becomes a stump entity, a felled trunk a new log entity.
//
// The bear: taiga::BearMotion on the bear entity holds the controller (the port of player() of docs/world.js: tank
// steering, swept-body collisions, climbing over rocks and logs, rearing up trunks, A* detours), which the engine's
// locomotion (a velocity policy for walk / run / jump) does not cover. Other modules move the bear through its
// Transform (taiga_core takes over a moved position and yaw).
//
// Saves: BearMotion is persistent (registered by taiga_core's setup); its doubles are kept as bit patterns so a load
// continues bit for bit.
#pragma once
#include "Bear.h"
#include "World.h"
#include "engine/core/Archive.h"
#include <bit>
#include <cstdint>
#include <vector>

namespace taiga {

inline void ioDouble(aiverse::Archive& a, double& v) {
    uint64_t u = std::bit_cast<uint64_t>(v);
    aiverse::io(a, u);
    if (!a.writing()) v = std::bit_cast<double>(u);
}

// On the bear entity: the controller. `placed` once it stood on the ground; lastX / lastZ / lastYaw = the Transform
// it wrote last tick (map metres, turns), so a Transform moved by another module is taken over.
// After a load the controller's record waits in `pending` until taiga_core has rebuilt the obstacle index.
struct BearMotion {
    bear::Controller ctl;
    std::vector<double> pending;
    bool placed = false;
    double lastX = 0, lastZ = 0, lastYaw = 0;
    friend void io(aiverse::Archive& a, BearMotion& m) {
        using aiverse::io;
        std::vector<double> rec;
        if (a.writing()) rec = m.pending.empty() ? m.ctl.save() : m.pending;
        uint32_t n = a.count(rec.size(), 8);
        if (!a.writing()) rec.assign(n, 0);
        for (uint32_t i = 0; i < n && a.ok(); ++i) ioDouble(a, rec[i]);
        io(a, m.placed);
        ioDouble(a, m.lastX); ioDouble(a, m.lastZ); ioDouble(a, m.lastYaw);
        if (!a.writing()) m.pending = std::move(rec);
    }
};

}  // namespace taiga
