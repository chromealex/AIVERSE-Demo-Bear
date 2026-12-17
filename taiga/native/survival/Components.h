#pragma once
// taiga_survival ECS state (stage 2). Every value the module keeps between ticks lives here, on entities or as world
// resources, registered for saves, rollback and the checksum in TaigaSurvival::setup. Engine state is reused where it
// exists: the satiety body is survival-ecology's mech::SurvivalState, a salmon's stock is mech::EcologyResourceNode,
// the snow and ice are PHYSIS (physis::writeSnowIce), the flood is the NEREID map water rise, a hidden salmon is
// game::kUnitHidden. Positions are world millimetres (tools/aiverse/reference/world.js coordinates x 1000); angles micro-radians.
#include "SurvivalRules.h"
#include "engine/core/Archive.h"
#include "engine/core/ECS.h"
#include <aiverselib/mechanics/SurvivalPersistence.h>
#include <cstdint>

namespace taiga::survival {
using aiverse::Archive;
using aiverse::Entity;

// Readers: other modules read these components (one writer per field: taiga_survival unless a field says otherwise)
// and send signals only through the inbox components SatietyInbox (bear) and SalmonCatch (salmon), which this module
// owns and consumes every tick. No trigger variables between modules; the HUD variables are display only.
//
// The one global singleton: the year of seasons.js (world-calendar clock). Everything else is on entities: the
// bear (Satiety, Trail, Hibernation, DenJob), the den mound (Den), every salmon (Salmon, EcologyResourceNode); the
// flood level is NEREID's map water rise, snow and ice are PHYSIS.
struct Year {
    int32_t season = kAutumn;
    i64 seasonTicks = 0, years = 0;
    i64 cold = 0, snowpack = 0, snowfall = 0;   // seasons.js climate() this tick, milli: river-ice frost, snow cover, falling snow
    bool winter() const { return season == kWinter; }
};
inline void io(Archive& a, Year& x) { a(x.season, x.seasonTicks, x.years, x.cold, x.snowpack, x.snowfall); }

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
// the food meter in milli % (0..100000) and in % (JS state.food)
inline i64 foodMilli(const Satiety& s) { const auto it = s.body.bodies.find(kBearBody); return it == s.body.bodies.end() ? 0 : it->second.hunger; }
inline double foodPercent(const Satiety& s) { return double(foodMilli(s)) / 1000.0; }

// Inbox on the bear (taiga_survival consumes it every tick): food other modules give or take, in milli %. Writers
// add to the fields (stage 3 prey, stage 4 cache meals); a meal also starts the 1.08 s eating hold.
struct SatietyInbox {
    i64 add = 0, loss = 0;
};
inline void io(Archive& a, SatietyInbox& x) { a(x.add, x.loss); }

// On the bear: its track a tick ago, its last heading while moving, whether it has moved at all (the calendar runs
// from then on) and whether it wades through a flooded bank.
// fishNear / nearX / nearZ: the nearest shown salmon within 31 m (the JS scent rule), world mm.
struct Trail {
    i64 lastX = 0, lastZ = 0, headX = 0, headZ = 0;
    bool moving = false, started = false, wading = false;
    bool fishNear = false;
    i64 nearX = 0, nearZ = 0;
};
inline void io(Archive& a, Trail& x) { a(x.lastX, x.lastZ, x.headX, x.headZ, x.moving, x.started, x.wading, x.fishNear, x.nearX, x.nearZ); }

// The weather preview of the start screen (main.js winterScene, the old ?winter=1 page): a playable 30 s time lapse
// from late autumn into winter at the pond, without survival. Map var taiga_preview = 1 (game.start initialVars) turns
// it on; the HUD's slider and play button send weather_seek / weather_play. `at` counts ticks of the lapse.
struct WeatherPreview { bool on = false, playing = true, placed = false; i64 at = 0; };
inline void io(Archive& a, WeatherPreview& x) { a(x.on, x.playing, x.placed, x.at); }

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
inline void io(Archive& a, DenJob& x) {
    a(x.request, x.state, x.a, x.b, x.hasNext, x.arrived, x.elapsed, x.last, x.working, x.dig, x.rake, x.nose);
}

// On the den mound (rules type "den"): den.js site and the progress of its stages.
struct Den {
    int32_t stage = int32_t(DenStage::Dig);
    i64 x = 0, y = 0, z = 0, workX = 0, workZ = 0, grassX = 0, grassZ = 0;
    i64 yaw = 0;                    // micro-radians
    bool roots = false;
    i64 dig = 0, collection = 0, lining = 0;   // micro 0..1e6
    i64 strokes = 0, scoops = 0;
    i64 shared = 0;                 // last den key given to stage 1's world
    int32_t activity = 0;           // camp.activity(): 0 none, 1 digging, 2 lining (the bear works at it now)
    bool shelter = false;           // the bear is at the finished den (bites x0.3)
    bool home() const { return stage == int32_t(DenStage::Home); }
};
inline void io(Archive& a, Den& x) {
    a(x.stage, x.x, x.y, x.z, x.workX, x.workZ, x.grassX, x.grassZ, x.yaw, x.roots, x.dig, x.collection, x.lining, x.strokes, x.scoops, x.shared,
      x.activity, x.shelter);
}

// On each salmon (rules type "salmon"), next to its mech::EcologyResourceNode: its pool and freezing point.
// Slots 0..28 are the resident fish, 29..48 the shoal of a salmon run (`active` while the run lasts). `held`: in the
// bear's jaws (stage 3's hunt), `bitten`: the bite came (counted), the release then hides it and starts its cooldown.
struct Salmon {
    int32_t slot = 0;
    i64 anchorX = 0, anchorZ = 0;
    i64 freeze = 1000;              // milli
    bool active = true, held = false, bitten = false;
    i64 food = 26000;               // milli % a catch gives now (26 %, 34 % during a salmon run)
};
inline void io(Archive& a, Salmon& x) { a(x.slot, x.anchorX, x.anchorZ, x.freeze, x.active, x.held, x.bitten, x.food); }

// Inbox on every salmon, written by stage 3's hunt: `held` while the fish is in the jaws (taiga_survival then leaves
// its Transform alone), `bite` once at the bite (.48 s; consumed here: counts the fish). Releasing a bitten salmon
// (held back to false) hides it and starts its cooldown. A salmon is catchable when its Unit is not kUnitHidden.
struct SalmonCatch {
    bool held = false, bite = false;
};
inline void io(Archive& a, SalmonCatch& x) { a(x.held, x.bite); }

}  // namespace taiga::survival
