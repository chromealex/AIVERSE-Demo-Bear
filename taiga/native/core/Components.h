// ECS components of the Тайга world, shared by all its native modules.
//
// Forest objects: every tree, rock and log of the seeded forest is an entity spawned by taiga_core when the bear first
// comes near its patch: a unit of a forest type (pine_young / pine / pine_tall / birch / rock / boulder / log / stump,
// owner 0) with the engine's Transform, Unit (facing) and AuthoredPose (height, tilt, size), drawn and hashed by the
// engine like any unit, plus taiga::Obstacle: its exact shape from docs/world.js for collisions. A broken tree becomes
// a stump entity (taiga::BrokenTree keeps the trunk that stood there), a felled trunk a new log entity. Other modules
// find these entities with the engine's unit hash (game.state(sim).hash) and read taiga::Obstacle for the shape.
//
// The bear: taiga::BearMotion on the bear entity holds the controller (the port of player() of docs/world.js).
// Other modules move the bear through its Transform (taiga_core takes over a moved position and yaw).
//
// Saves: all three are persistent components (registered by taiga_core's setup); doubles are kept as their bit
// patterns so a load continues bit for bit.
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

}  // namespace taiga

namespace taiga::geo {
inline void io(aiverse::Archive& a, RootPoint& p) { taiga::ioDouble(a, p.x); taiga::ioDouble(a, p.z); taiga::ioDouble(a, p.y); taiga::ioDouble(a, p.r); }
inline void io(aiverse::Archive& a, Root& r) { io(a, r.a); io(a, r.b); }
inline void io(aiverse::Archive& a, Block& b) {
    using aiverse::io;
    uint8_t kind = uint8_t(b.kind);
    io(a, kind);
    if (!a.writing()) b.kind = Kind(kind);
    for (double* d : {&b.x, &b.z, &b.r, &b.y, &b.h, &b.width, &b.leanX, &b.leanZ, &b.dx, &b.dz, &b.half, &b.y1, &b.y2,
                      &b.baseX, &b.baseZ, &b.length})
        taiga::ioDouble(a, *d);
    io(a, b.birch); io(a, b.fallen); io(a, b.tag); io(a, b.id);
    uint32_t n = a.count(b.roots.size());
    if (!a.writing()) b.roots.assign(n, Root{});
    for (uint32_t i = 0; i < n && a.ok(); ++i) io(a, b.roots[i]);
}
}  // namespace taiga::geo

namespace taiga {

// The collision shape of a forest object (docs/world.js block, original world metres) and its place in the forest:
// group kForest = generated object (patch i, j, index seq in the patch, the generator's order); kFallen = a felled
// trunk (seq = landing order). A stump keeps the slot of its tree.
struct Obstacle {
    enum : uint8_t { kForest = 0, kFallen = 1 };
    geo::Block shape;
    uint8_t group = kForest;
    int32_t i = 0, j = 0, seq = 0;
    friend void io(aiverse::Archive& a, Obstacle& o) {
        using aiverse::io;
        io(a, o.shape); io(a, o.group); io(a, o.i); io(a, o.j); io(a, o.seq);
    }
};

// On a stump entity: the trunk that stood there (the bear's climb and saves refer to it while it falls).
struct BrokenTree {
    geo::Block tree;
    friend void io(aiverse::Archive& a, BrokenTree& b) { io(a, b.tree); }
};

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
