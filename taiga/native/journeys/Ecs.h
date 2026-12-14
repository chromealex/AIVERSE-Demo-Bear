// Where taiga_journeys keeps its state in the simulation (ECS): the bear's skills, expeditions, quest log, tracking
// and field-book counters are JourneyData on the bear entity; every hunting area (journeys.js atlas.areas, the
// pressure of hunting and fishing) is an entity of type "hunt_area" with a Transform and HuntArea. The expedition
// logic (Expeditions.h, Skills.h, Guide.h) works on a Journeys value for one tick: load() / store().
#pragma once
#include "Components.h"
#include "Persist.h"
#include "../core/TaigaWorld.h"
#include "../shared/TaigaSite.h"
#include "engine/game/Components.h"
#include "engine/game/GameCore.h"
#include "engine/sim/CommonComponents.h"
#include <algorithm>

namespace taiga::trips {

inline void io(aiverse::Archive& a, Trip& t) {
    a(t.active, t.trail, t.x, t.z, t.yaw, t.originX, t.originZ, t.side, t.placed, t.back, t.animalX, t.animalZ, t.animalYaw, t.hold, t.n);
}
inline void io(aiverse::Archive& a, Site& s) { a(s.trail, s.x, s.z); }

struct JourneyData {
    aiverse::Real practice[skills::kSkills] = {};
    int64_t counts[kTrails] = {};
    std::vector<Site> sites;
    Trip trip;
    aiverse::lib::mechanics::QuestLog log;
    int64_t fishSeen = 0, gameSeen = 0, marksSeen = 0;
    bool seen = false, tracking = false;
    int64_t areasYear = 0;
    bool waypoint = false;
    aiverse::Real waypointX{}, waypointZ{};
    int64_t bookPresses = 0, tripPresses = 0;
    // inboxes, consumed by taiga_journeys each tick
    uint32_t keys = 0;                 // bits of the module command params pressed since the last tick (J 0, X 1, N 2)
    aiverse::Real scoops{};            // strokes of building and digging (taiga_construction): strength practice
    // where the bear was last tick (distance travelled)
    bool bearSeen = false;
    aiverse::Real bearX{}, bearZ{};
};
inline void io(aiverse::Archive& a, JourneyData& v) {
    a(v.practice, v.counts, v.sites, v.trip);
    aiverse::lib::mechanics::io(a, v.log);
    a(v.fishSeen, v.gameSeen, v.marksSeen, v.seen, v.tracking, v.areasYear, v.waypoint, v.waypointX, v.waypointZ,
      v.bookPresses, v.tripPresses, v.keys, v.scoops, v.bearSeen, v.bearX, v.bearZ);
}

// A hunting area on its entity: public, Components.h.
using HuntArea = taiga::stage4::HuntArea;
static_assert(skills::kSkills == taiga::stage4::kSkillCount);

inline void registerComponents(aiverse::Simulation& sim) {
    sim.registerPersistentComponent<JourneyData>("taiga.journeys.bear", 1);
    taiga::stage4::registerJourneys(sim);
}

inline JourneyData& data(aiverse::Simulation& sim, aiverse::Entity bear) {
    auto& w = sim.world();
    if (!w.has<JourneyData>(bear)) w.add<JourneyData>(bear);
    return w.get<JourneyData>(bear);
}

inline Journeys load(aiverse::Simulation& sim, aiverse::Entity bear) {
    using namespace aiverse;
    auto& w = sim.world();
    Journeys j;
    if (const auto* d = bear == kNullEntity ? nullptr : w.tryGet<JourneyData>(bear)) {
        for (int s = 0; s < skills::kSkills; ++s) j.skills.practice[size_t(s)] = d->practice[s];
        for (int t = 0; t < kTrails; ++t) j.atlas.counts[size_t(t)] = d->counts[t];
        j.atlas.sites = d->sites; j.atlas.trip = d->trip; j.atlas.log = d->log;
        j.fishSeen = d->fishSeen; j.gameSeen = d->gameSeen; j.marksSeen = d->marksSeen; j.seen = d->seen; j.tracking = d->tracking;
        j.areasYear = d->areasYear; j.waypoint = d->waypoint; j.waypointX = d->waypointX; j.waypointZ = d->waypointZ;
        j.bookPresses = d->bookPresses; j.tripPresses = d->tripPresses;
    }
    std::vector<HuntArea> rows;
    w.each<HuntArea, game::Unit>([&](Entity, HuntArea& a, game::Unit& u) { if (u.hp > Real{}) rows.push_back(a); });
    std::sort(rows.begin(), rows.end(), [](const HuntArea& l, const HuntArea& r) { return l.order < r.order; });
    for (const auto& a : rows) j.areas.push_back({a.x, a.z, a.fish, a.load});
    return j;
}

inline void store(aiverse::game::GameCore& game, aiverse::Simulation& sim, const site::Frame& f, aiverse::Entity bear, const Journeys& j) {
    using namespace aiverse;
    auto& w = sim.world();
    if (bear != kNullEntity) {
        auto& d = data(sim, bear);
        for (int s = 0; s < skills::kSkills; ++s) d.practice[s] = j.skills.practice[size_t(s)];
        for (int t = 0; t < kTrails; ++t) d.counts[t] = j.atlas.counts[size_t(t)];
        d.sites = j.atlas.sites; d.trip = j.atlas.trip; d.log = j.atlas.log;
        d.fishSeen = j.fishSeen; d.gameSeen = j.gameSeen; d.marksSeen = j.marksSeen; d.seen = j.seen; d.tracking = j.tracking;
        d.areasYear = j.areasYear; d.waypoint = j.waypoint; d.waypointX = j.waypointX; d.waypointZ = j.waypointZ;
        d.bookPresses = j.bookPresses; d.tripPresses = j.tripPresses;
    }
    // hunting areas: the i-th area on the i-th entity (in queue order), extra entities removed
    std::vector<std::pair<int64_t, Entity>> have;
    w.each<HuntArea, game::Unit>([&](Entity e, HuntArea& a, game::Unit& u) { if (u.hp > Real{}) have.push_back({a.order, e}); });
    std::sort(have.begin(), have.end(), [](const auto& l, const auto& r) { return l.first != r.first ? l.first < r.first : l.second.index < r.second.index; });
    for (size_t i = 0; i < j.areas.size(); ++i) {
        const auto& a = j.areas[i];
        Entity e = i < have.size() ? have[i].second : kNullEntity;
        if (e == kNullEntity) {
            const int type = game.rules().findType("hunt_area");
            if (type < 0) break;
            Vec3 at = f.toMap(a.x, a.z);
            at.y = game.groundHeight(sim, at);
            e = game.spawn(sim, uint16_t(type), 1, at);
            if (e == kNullEntity) break;
            w.add<HuntArea>(e);
        } else if (auto* t = w.tryGet<Transform>(e)) {
            Vec3 at = f.toMap(a.x, a.z);
            at.y = t->pos.y;
            if (at.x != t->pos.x || at.z != t->pos.z) { at.y = game.groundHeight(sim, at); t->pos = at; t->prevPos = at; }
        }
        auto& h = w.get<HuntArea>(e);
        h.order = int64_t(i); h.x = a.x; h.z = a.z; h.fish = a.fish; h.load = a.load;
    }
    for (size_t i = j.areas.size(); i < have.size(); ++i) {
        const Entity e = have[i].second;
        w.remove<HuntArea>(e);
        if (auto* u = w.tryGet<game::Unit>(e)) { u->flags |= game::kUnitSilent; u->hp = Real{}; }
    }
}

}  // namespace taiga::trips
