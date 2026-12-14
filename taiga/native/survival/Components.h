#pragma once
// taiga_survival ECS state (stage 2). Every value the module keeps between ticks lives here, on entities or as world
// resources, registered for saves, rollback and the checksum in TaigaSurvival::setup. Engine state is reused where it
// exists: the satiety body is survival-ecology's mech::SurvivalState, a salmon's stock is mech::EcologyResourceNode,
// the snow and ice are PHYSIS (physis::writeSnowIce), the flood is the NEREID map water rise, a hidden salmon is
// game::kUnitHidden. Positions are world millimetres (docs/world.js coordinates x 1000); angles micro-radians.
#include "SurvivalRules.h"
#include "engine/core/Archive.h"
#include "engine/core/ECS.h"
#include <aiverselib/mechanics/SurvivalPersistence.h>
#include <cstdint>

namespace taiga::survival {
using aiverse::Archive;
using aiverse::Entity;

// The one global singleton: the year of seasons.js (world-calendar clock). Everything else is on entities: the
// bear (Satiety, Trail, Hibernation, DenJob), the den mound (Den), every salmon (Salmon, EcologyResourceNode); the
// flood level is NEREID's map water rise, snow and ice are PHYSIS.
struct Year {
    int32_t season = kAutumn;
    i64 seasonTicks = 0, years = 0;
};
inline void io(Archive& a, Year& x) { a(x.season, x.seasonTicks, x.years); }

// On the bear: satiety (survival-ecology body kBearBody, hunger = the food meter 0..100000), meals, salmon caught,
// and how the bear's run ended (0 playing, 1 starved, 2 winter without a den).
struct Satiety {
    mech::SurvivalState body;
    i64 overflow = 0;               // milli %, cumulative
    i64 mealUntil = 0;              // tick
    i64 fish = 0;
    int32_t lost = 0;
    bool lostTold = false;
};
inline void io(Archive& a, Satiety& x) { a(x.body, x.overflow, x.mealUntil, x.fish, x.lost, x.lostTold); }

// On the bear: its track a tick ago, its last heading while moving, whether it has moved at all (the calendar runs
// from then on) and whether it wades through a flooded bank.
struct Trail {
    i64 lastX = 0, lastZ = 0, headX = 0, headZ = 0;
    bool moving = false, started = false, wading = false;
};
inline void io(Archive& a, Trail& x) { a(x.lastX, x.lastZ, x.headX, x.headZ, x.moving, x.started, x.wading); }

// On the bear: hibernation left (ticks).
struct Hibernation { i64 sleepTicks = 0; };
inline void io(Archive& a, Hibernation& x) { a(x.sleepTicks); }

// A leg of the scripted den walk (den.js job), micro units.
struct DenLeg { i64 x = 0, z = 0, endX = 0, endZ = 0, yaw = 0, angle = 0, duration = 0; };
inline void io(Archive& a, DenLeg& x) { a(x.x, x.z, x.endX, x.endZ, x.yaw, x.angle, x.duration); }

// On the bear: the den job of seasons.js update() (the request, the walk to the cut, the work) and its pose.
struct DenJob {
    bool request = false;           // B / "den" / "build_den" this tick
    int32_t state = 0;              // 0 none, 1 walking or working
    DenLeg a, b;
    bool hasNext = false, arrived = false;
    i64 elapsed = 0, last = 0;      // micro-seconds, micro
    bool working = false;           // last p.working written
    i64 dig = 0, rake = 0, nose = 0;   // p.dig, p.rake, p.noseDown, milli
};
inline void io(Archive& a, DenJob& x) { a(x.request, x.state, x.a, x.b, x.hasNext, x.arrived, x.elapsed, x.last, x.working, x.dig, x.rake, x.nose); }

// On the den mound (rules type "den"): den.js site and the progress of its stages.
struct Den {
    int32_t stage = int32_t(DenStage::Dig);
    i64 x = 0, y = 0, z = 0, workX = 0, workZ = 0, grassX = 0, grassZ = 0;
    i64 yaw = 0;                    // micro-radians
    bool roots = false;
    i64 dig = 0, collection = 0, lining = 0;   // micro 0..1e6
    i64 strokes = 0, scoops = 0;
    i64 shared = 0;                 // last den key given to stage 1's world
    bool home() const { return stage == int32_t(DenStage::Home); }
};
inline void io(Archive& a, Den& x) {
    a(x.stage, x.x, x.y, x.z, x.workX, x.workZ, x.grassX, x.grassZ, x.yaw, x.roots, x.dig, x.collection, x.lining, x.strokes, x.scoops, x.shared);
}

// On each salmon (rules type "salmon"), next to its mech::EcologyResourceNode: its pool and freezing point.
// Slots 0..28 are the resident fish, 29..48 the shoal of a salmon run (`active` while the run lasts). `held`: in the
// bear's jaws (stage 3's hunt), `bitten`: the bite came (counted), the release then hides it and starts its cooldown.
struct Salmon {
    int32_t slot = 0;
    i64 anchorX = 0, anchorZ = 0;
    i64 freeze = 1000;              // milli
    bool active = true, held = false, bitten = false;
};
inline void io(Archive& a, Salmon& x) { a(x.slot, x.anchorX, x.anchorZ, x.freeze, x.active, x.held, x.bitten); }

}  // namespace taiga::survival
