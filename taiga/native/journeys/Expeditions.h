// Expeditions of the original docs/journeys.js (trails, destination, the trip state machine and its rewards),
// with the trip's progress kept by the engine's quest-journal package (aiverselib/mechanics/QuestJournal.h): one
// repeatable quest per trail, one stage per step of the route, objectives fed by (key, amount) facts. The journal
// lines the package returns become the player's notes. Pure code over plain data; TaigaJourneys.cpp drives it.
#pragma once
#include "../shared/TaigaMath.h"
#include "../shared/TaigaTerrain.h"
#include "Skills.h"
#include <aiverselib/mechanics/QuestJournal.h>
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace taiga::trips {

using aiverse::Real;
using aiverse::operator""_fx;
using m::P;
namespace q = aiverse::lib::mechanics;

enum Trail : int { kFalls = 0, kMarsh = 1, kStag = 2, kIce = 3, kTrails = 4 };
struct TrailDef {
    const char* id; const char* name; const char* hint;
    std::array<int64_t, 3> reward;  // logs, branches, grass added to the camp stock
    int skill;                      // trained by 20 points on completion
    int radius;                     // base distance from home (journeys.js destination)
};
inline const std::array<TrailDef, kTrails>& trails() {
    static const std::array<TrailDef, kTrails> t{{
        {"falls", "Лососевый каскад", "Поймайте лосося у водопада", {0, 4, 2}, skills::kHunting, 90},
        {"marsh", "Камышовая топь", "Пересеките озеро от берега до берега", {1, 0, 5}, skills::kSwimming, 130},
        {"stag", "Белый олень", "Подкрадитесь к оленю и понаблюдайте за ним", {2, 3, 0}, skills::kScent, 158},
        {"ice", "Ледяной грот", "Найдите ледяную арку на перевале", {3, 2, 2}, skills::kStrength, 190},
    }};
    return t;
}
inline std::string bounty(int trail) {
    static const char* names[3] = {"Брёвна", "Ветки", "Трава"};
    std::string out;
    for (int i = 0; i < 3; ++i) {
        const auto v = trails()[size_t(trail)].reward[size_t(i)];
        if (!v) continue;
        if (!out.empty()) out += " · ";
        out += std::string(names[i]) + " +" + std::to_string(v);
    }
    return out;
}

// ---- quest definitions: quest id = trail + 1; stage ids from 1; event keys below.
enum EventKey : int64_t { kEvReturned = 1, kEvSalmon = 2, kEvShoreA = 3, kEvMiddle = 4, kEvShoreB = 5, kEvWatched = 6, kEvArch = 7 };
inline int64_t questId(int trail) { return trail + 1; }
inline const q::QuestDefs& questDefs() {
    static const q::QuestDefs defs = [] {
        q::QuestDefs d;
        auto quest = [&](int trail, std::vector<int64_t> keys) {
            q::QuestDef def;
            def.id = questId(trail); def.version = 1; def.repeatable = true; def.canAbandon = true;
            keys.push_back(kEvReturned);
            for (size_t i = 0; i < keys.size(); ++i) {
                q::QuestStage s;
                s.id = int64_t(i + 1);
                s.objectives.push_back({1, keys[i], 1, false});
                s.nextStage = i + 1 < keys.size() ? int64_t(i + 2) : 0;
                def.stages.push_back(s);
            }
            d[def.id] = def;
        };
        quest(kFalls, {kEvSalmon});
        quest(kMarsh, {kEvShoreA, kEvMiddle, kEvShoreB});
        quest(kStag, {kEvWatched});
        quest(kIce, {kEvArch});
        return d;
    }();
    return defs;
}

// ---- world access
struct World {
    std::function<Real(Real, Real)> bank;       // shore distance (taiga_survival TaigaWater), negative in water
    std::function<Real(Real, Real)> ground;     // ground height (engine heightfield; the original used elevation())
    std::function<Real(Real, Real)> clearance;  // distance to the nearest obstacle edge
};

struct Destination { int trail = 0; Real x{}, z{}; int64_t n = 0; };

// journeys.js destination(base, kind, n): the n-th site of a trail around home.
inline Destination destination(const World& w, P base, int trail, int64_t n) {
    const Real radius = m::num(trails()[size_t(trail)].radius + std::min<int64_t>(5, n) * 36);
    const Real bearing = Real::fromRatio(int64_t(terrain::hash(n, int64_t(trails()[size_t(trail)].id[0]), 233)), int64_t(1) << 32) * m::tau();
    bool have = false;
    Real bestScore{};
    P best = base;
    auto candidate = [&](P c, Real bonus) {
        const Real d = m::range(base, c);
        if (d < radius * m::k(.65) || d > radius * m::k(1.6)) return;
        const Real heading = ((c.x - base.x) * m::cosr(bearing) + (c.z - base.z) * m::sinr(bearing)) / d;
        const Real score = bonus - m::abs(d - radius) * m::k(.12) + heading * 6_fx;
        if (!have || score > bestScore) { have = true; bestScore = score; best = c; }
    };
    if (trail == kFalls || trail == kMarsh) {
        const int64_t ci = m::round(base.x / 108_fx), cj = m::round(base.z / 82_fx);
        for (int64_t i = ci - 6; i <= ci + 6; ++i)
            for (int64_t j = cj - 7; j <= cj + 7; ++j) candidate(trail == kFalls ? terrain::pool(i, j) : terrain::pond(i, j), Real{});
    } else {
        for (int i = 0; i < 240; ++i) {
            const Real angle = bearing + m::num(i) * m::k(2.4), r = radius * (m::k(.82) + m::k(.36) * m::ratio(i % 13, 12));
            const Real x = base.x + m::cosr(angle) * r, z = base.z + m::sinr(angle) * r;
            const Real bank = w.bank(x, z);
            if (bank < m::num(trail == kIce ? 14 : 6)) continue;
            candidate({x, z}, trail == kIce ? w.ground(x, z) * 3_fx + terrain::meadow(x, z, bank) * 5_fx : terrain::meadow(x, z, bank) * 16_fx);
        }
    }
    return {trail, best.x, best.z, n};
}

// The trip in progress (journeys.js atlas.trip). The route step is the quest's stage.
struct Trip {
    bool active = false;
    int trail = 0;
    Real x{}, z{}, yaw{};           // destination (moved to a clearing for stag / ice when first approached)
    Real originX{}, originZ{};
    int side = 1;                   // marsh: which shore comes first
    bool placed = false, back = false;
    Real animalX{}, animalZ{}, animalYaw{}, hold{};  // the white stag
    int64_t n = 0;
};
struct Site { int trail = 0; Real x{}, z{}; };       // completed expeditions (atlas.sites, newest first, max 24)

struct Atlas {
    std::array<int64_t, kTrails> counts{};
    std::vector<Site> sites;
    Trip trip;
    q::QuestLog log;
};

// journeys.js options(): the next destination of each trail, away from earlier sites.
inline std::array<Destination, kTrails> options(const World& w, const Atlas& a, P home) {
    std::array<Destination, kTrails> out{};
    for (int t = 0; t < kTrails; ++t) {
        int64_t n = a.counts[size_t(t)];
        Destination d;
        for (int i = 0; i < 12; ++i) {
            d = destination(w, home, t, n++);
            bool near = false;
            for (const auto& s : a.sites) if (m::range({s.x, s.z}, {d.x, d.z}) < 24_fx) near = true;
            if (!near) break;
        }
        out[size_t(t)] = d;
    }
    return out;
}

// journeys.js clearing(q): the most open spot near the destination.
inline P clearing(const World& w, P c) {
    Real best = -m::num(1000);
    P spot = c;
    for (int i = 0; i < 50; ++i) {
        const Real x = c.x + m::sinr(m::k(2.4) * m::num(i)) * m::num(i) * m::k(.25), z = c.z + m::cosr(m::k(2.4) * m::num(i)) * m::num(i) * m::k(.25);
        if (w.bank(x, z) < 3_fx) continue;
        const Real score = m::min(4_fx, w.clearance(x, z));
        if (score > best) { best = score; spot = {x, z}; }
        if (best > 3_fx) break;
    }
    return spot;
}

struct BearState { Real x{}, z{}, speed{}; bool running = false; bool hunting = false; };
struct Notes {
    std::vector<std::string> messages;   // to the player
    std::vector<q::QuestEvent> events;   // facts for the quest log this tick
    bool completed = false;              // reward the camp (bus mailbox) and train the trail's skill
    int trail = 0;
};

inline int64_t stageOf(const Atlas& a) {
    const auto it = a.log.quests.find(questId(a.trip.trail));
    return it == a.log.quests.end() ? 0 : it->second.stage;
}

// journeys.js watch(): the stag turns to the bear, flees from a running one; three still seconds within 10 m.
inline void watch(const World& w, Trip& t, const BearState& b, Real dt, Notes& out) {
    const Real d = m::range({t.animalX, t.animalZ}, {b.x, b.z});
    const bool bolt = d < 13_fx && b.running;
    Real angle = m::atan2r(t.animalZ - b.z, b.x - t.animalX);
    if (bolt) angle = angle + m::pi();
    const Real turn = m::atan2r(m::sinr(angle - t.animalYaw), m::cosr(angle - t.animalYaw));
    t.animalYaw = t.animalYaw + turn * m::min(1_fx, dt * 4_fx);
    if (bolt && m::range({t.animalX, t.animalZ}, {t.x, t.z}) < 14_fx) {
        const Real x = t.animalX + m::cosr(angle) * dt * 4_fx, z = t.animalZ - m::sinr(angle) * dt * 4_fx;
        if (w.bank(x, z) > m::k(.5) && w.clearance(x, z) > m::k(.49)) { t.animalX = x; t.animalZ = z; }
    }
    t.hold = (d <= 10_fx && !bolt && b.speed < m::k(.25) && !b.hunting) ? t.hold + dt : Real{};
    if (t.hold >= 3_fx) out.events.push_back({kEvWatched, 1});
}

// journeys.js advance(): turn what the bear does near the destination into quest facts.
inline void advance(const World& w, Trip& t, int64_t stage, const BearState& b, Real dt, bool caughtSalmon, Notes& out) {
    const P me{b.x, b.z};
    if (t.back) {
        if (m::range(me, {t.originX, t.originZ}) < 5_fx) out.events.push_back({kEvReturned, 1});
        return;
    }
    if (m::range({t.x, t.z}, me) > 55_fx) return;
    if (!t.placed) {
        if (t.trail == kStag || t.trail == kIce) { const P c = clearing(w, {t.x, t.z}); t.x = c.x; t.z = c.z; }
        t.yaw = m::atan2r(t.originZ - t.z, t.x - t.originX);
        t.animalX = t.x; t.animalZ = t.z; t.animalYaw = Real{}; t.hold = Real{};
        t.placed = true;
    }
    switch (t.trail) {
    case kFalls:
        if (m::range({t.x, t.z}, me) < 9_fx && caughtSalmon) out.events.push_back({kEvSalmon, 1});
        break;
    case kMarsh: {  // the middle checkpoint keeps the bear from walking round the bank; an ice crossing counts too
        const P first{t.x + m::num(10 * t.side), t.z}, far{t.x - m::num(10 * t.side), t.z};
        if (stage == 1 && m::range(me, first) < 4_fx) out.events.push_back({kEvShoreA, 1});
        if (stage == 2 && m::range(me, {t.x, t.z}) < 4_fx && w.bank(b.x, b.z) < -2_fx) out.events.push_back({kEvMiddle, 1});
        if (stage == 3 && m::range(me, far) < 4_fx) out.events.push_back({kEvShoreB, 1});
        break;
    }
    case kStag: watch(w, t, b, dt, out); break;
    default:
        if (m::range({t.x, t.z}, me) < m::k(2.6)) out.events.push_back({kEvArch, 1});
    }
}

// Where the guide arrow points and what it says (journeys.js route).
struct Route { std::string task; P at; };
inline Route route(const Atlas& a, const BearState& b) {
    const Trip& t = a.trip;
    const int64_t stage = stageOf(a);
    if (t.back) return {"Вернитесь за наградой", {t.originX, t.originZ}};
    if (t.trail == kMarsh) {
        if (stage <= 1) return {"К первому берегу", {t.x + m::num(10 * t.side), t.z}};
        if (stage == 2) return {"К середине озера", {t.x, t.z}};
        return {"На другой берег", {t.x - m::num(10 * t.side), t.z}};
    }
    if (t.trail == kStag && t.placed) {
        const P deer{t.animalX, t.animalZ};
        if (m::range({b.x, b.z}, deer) < 10_fx)
            return {b.running ? std::string("Перейдите на шаг") : "Замрите · " + std::to_string(-m::floor(-(3_fx - t.hold))) + " с", deer};
        return {"Подойдите шагом", deer};
    }
    return {trails()[size_t(t.trail)].hint, {t.x, t.z}};
}

// Start a trip to `d` (journeys.js start); `home` is where the reward is collected.
inline bool start(Atlas& a, const Destination& d, P home, P bear, uint32_t tick, Notes& out) {
    if (a.trip.active) return false;
    const q::QuestCommand cmd{q::QuestCommandKind::Start, questId(d.trail), 0};
    if (!q::stepQuests(questDefs(), a.log, tick, std::span<const q::QuestCommand>(&cmd, 1), {})) return false;
    a.trip = Trip{};
    a.trip.active = true; a.trip.trail = d.trail; a.trip.x = d.x; a.trip.z = d.z; a.trip.n = d.n;
    a.trip.originX = home.x; a.trip.originZ = home.z;
    a.trip.side = bear.x < d.x ? -1 : 1;
    out.messages.push_back(std::string("В путь · ") + trails()[size_t(d.trail)].name);
    return true;
}
inline bool cancel(Atlas& a, uint32_t tick, Notes& out) {
    if (!a.trip.active) return false;
    const q::QuestCommand cmd{q::QuestCommandKind::Abandon, questId(a.trip.trail), 0};
    if (!q::stepQuests(questDefs(), a.log, tick, std::span<const q::QuestCommand>(&cmd, 1), {})) return false;
    a.trip = Trip{};
    out.messages.push_back("Маршрут отменён");
    return true;
}

// One tick of the trip: facts -> quest log -> route state and rewards.
inline void step(const World& w, Atlas& a, const BearState& b, Real dt, bool caughtSalmon, uint32_t tick, Notes& out) {
    if (!a.trip.active) {
        q::stepQuests(questDefs(), a.log, tick, {}, {});
        return;
    }
    advance(w, a.trip, stageOf(a), b, dt, caughtSalmon, out);
    const auto lines = q::stepQuests(questDefs(), a.log, tick, {}, std::span<const q::QuestEvent>(out.events));
    if (!lines) return;
    const auto& def = trails()[size_t(a.trip.trail)];
    const int64_t last = int64_t(questDefs().at(questId(a.trip.trail)).stages.size());
    for (const auto& e : *lines) {
        if (e.kind == q::JournalKind::StageReached && e.stage == last && !a.trip.back) {  // journeys.js discover()
            a.trip.back = true;
            out.messages.push_back(std::string(def.name) + " · возвращайтесь к началу маршрута");
        }
        if (e.kind == q::JournalKind::Completed) {  // journeys.js complete()
            out.completed = true; out.trail = a.trip.trail;
            ++a.counts[size_t(a.trip.trail)];
            a.sites.insert(a.sites.begin(), Site{a.trip.trail, a.trip.x, a.trip.z});
            if (a.sites.size() > 24) a.sites.resize(24);
            out.messages.push_back("Экспедиция завершена · " + bounty(a.trip.trail));
            a.trip = Trip{};
            break;
        }
    }
}

}  // namespace taiga::trips
