// Stage 4's public journey state (taiga_journeys), for the other modules. One writer per field: taiga_journeys,
// every tick. Positions of the hunting areas: world metres in HuntArea, map metres in the entity's Transform.
//   - Skills on the bear: skill levels 0..5 (journeys.js skills);
//   - Trip (ECS resource): the running expedition (journeys.js atlas.trip);
//   - HuntArea on every "hunt_area" entity: the hunting / fishing pressure of journeys.js atlas.areas.
// Registered as persistent by taiga_journeys's setup (registerJourneys).
#pragma once
#include "engine/core/Archive.h"
#include "engine/core/Fixed.h"
#include "engine/sim/Simulation.h"

namespace taiga::stage4 {

enum SkillId : int { kSkillStamina = 0, kSkillSwimming = 1, kSkillStrength = 2, kSkillScent = 3, kSkillHunting = 4, kSkillCount = 5 };

struct Skills {
    int32_t level[kSkillCount] = {};
    friend void io(aiverse::Archive& a, Skills& v) { a(v.level); }
};

struct Trip {
    int32_t trail = -1;          // -1 none, 0 falls, 1 marsh, 2 stag, 3 ice (Expeditions.h trails())
    int32_t stage = 0;           // quest stage of the route
    int64_t count = 0;           // expeditions finished in total
    aiverse::Real x{}, z{};      // where the route leads now (destination, then home), map metres (while trail >= 0)
    aiverse::Real goalX{}, goalZ{};   // the trail's destination (journeys.js trip q), map metres (while trail >= 0)
    friend void io(aiverse::Archive& a, Trip& v) { a(v.trail, v.stage, v.count, v.x, v.z, v.goalX, v.goalZ); }
};

struct HuntArea {
    int64_t order = 0;           // position in atlas.areas
    aiverse::Real x{}, z{};      // world metres
    bool fish = false;           // a fishing ground (else game)
    aiverse::Real load{};        // pressure: >= 2 thinning, >= 3 exhausted
    friend void io(aiverse::Archive& a, HuntArea& v) { a(v.order, v.x, v.z, v.fish, v.load); }
};

inline void registerJourneys(aiverse::Simulation& sim) {
    sim.registerPersistentComponent<Skills>("taiga.stage4.skills", 1);
    sim.registerPersistentComponent<HuntArea>("taiga.journeys.area", 1);
    sim.registerPersistentResource<Trip>("taiga.stage4.trip", 1);
    if (!sim.world().resource<Trip>()) sim.world().setResource<Trip>(Trip{});
}

}  // namespace taiga::stage4
