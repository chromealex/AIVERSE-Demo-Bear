// Stage 3 public ECS state (taiga_wildlife, taiga_family): what other modules read from the hunt, the family and
// nature's year. One writer per field, written every tick by its owner; persistent (registered by the owner's setup
// by the owner's setup), so a reader sees last tick's value after a load as well.
// Positions are map metres (the Transform frame). The module internals stay in wildlife/Wildlife.cpp and family/Life.h.
#pragma once
#include "engine/core/Archive.h"
#include "engine/core/ECS.h"
#include "engine/core/Fixed.h"
#include "engine/sim/Simulation.h"
#include <cstdint>

namespace taiga::stage3 {

using Real = aiverse::Real;

// On the bear, written by taiga_wildlife: the catch and the nose (wildlife.js / journeys.js scent).
struct Hunter {
    int64_t game = 0;          // hares and deer caught (total; JS state.game)
    int32_t scentKind = 0;     // 0 nothing, 1 hare, 2 deer, 3 salmon: the strongest scent within the nose's reach
    Real scentX{}, scentZ{};
    friend void io(aiverse::Archive& a, Hunter& h) {
        using aiverse::io;
        io(a, h.game); io(a, h.scentKind); io(a, h.scentX); io(a, h.scentZ);
    }
};

// On the bear, written by taiga_family: the hero and its family (dynasty.js).
struct Dynasty {
    int32_t generation = 1;
    int32_t winters = 0;       // winters of the current hero
    int32_t alert = 0;         // 0 none, 1 lone wolf, 2 rival bear, 3 wolf pack
    int32_t marks = 0;         // tree marks made (cumulative)
    bool grown = false;        // the litter is grown: the "heir" command is available
    bool sharing = false;      // feeding cubs: the bear hunts even when full
    bool paired = false;       // the hero has a partner
    bool following = false;    // the family follows the bear (H), off camp duty
    Real size = Real::fromInt(1);   // body scale (cub .64 .. elder 1.1)
    Real care{};               // cubs' care 0..100 (0 without cubs)
    Real yield = Real::fromInt(1);  // food from game x (marked land, drought, sharing)
    int32_t sleepCost = 18;    // dynasty.js s.sleepCost before stage 4's insulation: 18 + min(winters, 10) + 10 early frost
    Real drain = Real::fromInt(1);  // s.drain without resting: 1 + .035 min(winters, 10) + .35 drought + .65 winter frost
    Real warningT{};           // seconds until the next wolf springs (0 none), for the HUD
    bool warningCub = false;   // that wolf goes for a cub
    friend void io(aiverse::Archive& a, Dynasty& d) {
        using aiverse::io;
        io(a, d.generation); io(a, d.winters); io(a, d.alert); io(a, d.marks); io(a, d.grown); io(a, d.sharing); io(a, d.paired); io(a, d.following);
        io(a, d.size); io(a, d.care); io(a, d.yield); io(a, d.sleepCost); io(a, d.drain); io(a, d.warningT); io(a, d.warningCub);
    }
};

// ECS resource, written by taiga_family: events.js nature(), the year's outlook and the running incident.
struct Nature {
    int32_t outlook = 0;       // 0 quiet, 1 poor harvest, 2 herd migration, 3 drought, 4 early frost
    int32_t incident = 0;      // 0 none, 1 flood, 2 fire, 3 wolf pack, 4 salmon run
    Real elapsed{}, left{};    // seconds since the incident began, seconds left
    Real fireX{}, fireZ{}, fireR{};   // the forest fire while incident == 2
    friend void io(aiverse::Archive& a, Nature& n) {
        using aiverse::io;
        io(a, n.outlook); io(a, n.incident); io(a, n.elapsed); io(a, n.left); io(a, n.fireX); io(a, n.fireZ); io(a, n.fireR);
    }
};

// Registration by the owners' setup: taiga_wildlife registers Hunter, taiga_family Dynasty and Nature.
inline void registerHunter(aiverse::Simulation& sim) { sim.registerPersistentComponent<Hunter>("taiga.stage3.hunter", 1); }
inline void registerFamily(aiverse::Simulation& sim) {
    sim.registerPersistentComponent<Dynasty>("taiga.stage3.dynasty", 1);
    sim.registerPersistentResource<Nature>("taiga.stage3.nature", 1);
    if (!sim.world().resourceConst<Nature>()) sim.world().setResource<Nature>(Nature{});
}

// Readers: the bear's components or defaults.
inline const Hunter& hunter(const aiverse::World& w, aiverse::Entity bear) {
    static const Hunter none{};
    const auto* h = w.tryGetConst<Hunter>(bear);
    return h ? *h : none;
}
inline const Dynasty& dynasty(const aiverse::World& w, aiverse::Entity bear) {
    static const Dynasty none{};
    const auto* d = w.tryGetConst<Dynasty>(bear);
    return d ? *d : none;
}
inline Nature nature(const aiverse::World& w) {
    const auto* n = w.resourceConst<Nature>();
    return n ? *n : Nature{};
}

}  // namespace taiga::stage3
