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
// The bear: taiga::BearMotion on the bear entity holds the controller (the port of player() of tools/aiverse/reference/world.js: tank
// steering, swept-body collisions, climbing over rocks and logs, rearing up trunks, A* detours), which the engine's
// locomotion (a velocity policy for walk / run / jump) does not cover. Other modules move the bear through its
// Transform (taiga_core takes over a moved position and yaw).
//
// No trigger variables between modules: a module's state is its own components (on the entity they describe) or ECS
// resources, declared in its Components.h; others read them. One writer per field. Signals to another module are
// inbox fields of a component that module owns and consumes (events of the engine, sim.emit, reach only modules later
// in the tick). Keys: game.json topDown.moduleActions sends each key straight to its owner module's own command.
// Trigger variables remain for HUD display only.
//
// Saves: BearMotion, BearHold and WorldFrost are persistent (registered by taiga_core's setup); doubles are kept as
// bit patterns so a load continues bit for bit.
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


// On the bear entity: what other modules tell the controller (main.js). One writer per field, written every tick by
// its owner (fields stay as written: an owner clears its own). taiga_core reads it before stepping the bear.
struct BearHold {
    double meal = 0;          // stage 2: seconds of the current meal left; > 0.32 holds the bear (JS state.meal)
    bool hunting = false;     // stage 3: a hunt animation holds the bear
    bool gesture = false;     // stage 3: a gesture (call, mark) holds the bear
    bool signal = false;      // stage 3: p.signal, calling the cubs
    double oldAge = 0;        // stage 3: p.oldAge 0..1, slower sprint
    bool busy = false;        // stage 4: a building job holds the bear
    bool planning = false;    // stage 4: planning panel open, the bear is not updated
    bool working = false;     // stage 4 / stage 2 den: p.working (digging, building)
    double swimming = 0;      // stage 4: swimming skill level (p.swimming)
    bool held() const { return hunting || gesture || meal > .32 || busy; }
    friend void io(aiverse::Archive& a, BearHold& h) {
        using aiverse::io;
        ioDouble(a, h.meal); io(a, h.hunting); io(a, h.gesture); io(a, h.signal); ioDouble(a, h.oldAge);
        io(a, h.busy); io(a, h.planning); io(a, h.working); ioDouble(a, h.swimming);
    }
};

// ECS resource: the season's effect on the ground of tools/aiverse/reference/world.js (world.setFrost, the river surge), written every
// tick by the season owner (stage 2), read by taiga_core for the bear's footing and water level. World.js's frost
// model (shares 0..1) is not PHYSIS's snowpack in metres; stage 2 drives PHYSIS / NEREID for the picture as well.
struct WorldFrost {
    double cold = 0, snow = 0, surge = 0;
    friend void io(aiverse::Archive& a, WorldFrost& f) { ioDouble(a, f.cold); ioDouble(a, f.snow); ioDouble(a, f.surge); }
};

// The bear's pose for readers (other modules): position / height / speed / climb of the controller, world metres.
// Climb kind: 0 walking, 1 tree, 2 over a rock or log, 3 jump; the obstacle in climb.ob.
inline int climbKind(const bear::Pose& p) { return p.hasClimb ? (p.climb.tree ? 1 : p.climb.jump ? 3 : 2) : 0; }

}  // namespace taiga
