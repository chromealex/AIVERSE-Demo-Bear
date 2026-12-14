// The bear lineage of Тайга (docs/dynasty.js founder/succeed + events.js nature state), as one saved record.
// Kept in NativeState as versioned bytes ("life"); the field order of io() is the save format (bump kLifeVersion).
#pragma once
#include "../wildlife/Steer.h"
#include "engine/core/Archive.h"
#include "engine/mechanics/Melee.h"
#include "engine/mechanics/MobBehaviour.h"
#include "engine/mechanics/Persistence.h"
#include <string>
#include <vector>

namespace taiga::steer {
inline void io(aiverse::Archive& a, Body& b) { a(b.p, b.y, b.yaw, b.phase, b.gait, b.run, b.size, b.swim); }
}
namespace aiverse::lib::mechanics {
inline void io(aiverse::Archive& a, MobState& s) { a(s.mode, s.target, s.goal, s.legFrom, s.until, s.lastTick, s.initialized); }
}

namespace taiga::family {

using steer::Body;
using steer::Fixed;
using steer::V2;

inline constexpr uint32_t kLifeVersion = 3;

// Names of the heirs (dynasty.js: odd generations get Искра and Кедр, even ones Роса and Гром).
inline const char* const kNames[] = {"Бурый", "Искра", "Кедр", "Роса", "Гром"};

struct Mark { V2 p{}; Fixed yaw{}; };
struct Ancestor { int64_t name = 0, winters = 0, marks = 0, kills = 0, deeds = 0; };

// An animal driven by this module: a cub, the mother, the partner, a lone wolf or rival, a pack wolf.
enum Role : int64_t { kNone = 0, kMother, kCub, kMate, kPartner, kWolf, kRival, kPackWolf };
struct Actor {
    int64_t role = kNone;
    bool active = false, onBark = false;
    Body b{};
    uint64_t entity = 0;                  // Entity::packed() of its unit (0: none)
    Fixed flee{}, rest{}, roar{};         // flee: time (s) until it leaves; rest: seconds before the next spring
    Fixed staggerT = Fixed::fromInt(-1);  // knock-back progress 0..1 (-1: none)
    V2 staggerDir{};
    int64_t staggerSide = 0;
    V2 attackAt{};                        // the point a wolf committed to
    bool attackCub = false;
    aiverse::lib::mechanics::MeleeState leap{};   // wind-up -> leap of a wolf (Melee.h phases)
    aiverse::lib::mechanics::MobState mob{};      // approach / circling (MobBehaviour.h)
    V2 patch{};                           // roaming spot near the family base
    int64_t cycle = -1;
    V2 tree{}; Fixed treeR{}, treeT = Fixed::fromInt(-1);   // climbing lesson
    int64_t task = 0;                     // village work task while at its target (stage 4 worker enum), 0 otherwise
};

// nature(): the year's outlook and the incident schedule. Kinds: 1 flood, 2 fire, 3 pack, 4 salmon.
struct Nature {
    uint64_t seed = 0, draw = 0;
    int64_t year = -1, outlook = 0, last = 0;
    std::vector<int64_t> bag, years;
    Fixed wait = Fixed::fromInt(-1);
    int64_t kind = 0, season = 0;
    Fixed elapsed{}, duration{};
    V2 fire{};
};

struct Life {
    int64_t name = 0, generation = 1, winters = 0, age = 0, born = 0, feeds = 0, repelled = 0, kills = 0, deeds = 0;
    bool paired = false, fished = false, swam = false, climbed = false, guarded = false, grown = false, contested = false;
    bool following = false;
    Fixed care{}, pressure{};
    int64_t alert = 0;                    // 0 none, 1 lone wolf, 2 rival, 3 pack (TaigaBus kAlert)
    int64_t cubs[2] = {1, 2};             // indices into kNames
    std::vector<Mark> marks;
    std::vector<Ancestor> history;
    std::vector<std::string> logs;        // dynasty.js l.logs: the journal's chronicle, newest first, at most 16
    // dynasty.js annualGoal() l.deed: the yearly task of a hero whose cubs are grown (counts at the year's start)
    struct Deed { int64_t year = -1, fish = 0, game = 0; bool far = false, done = false; } deed;
    // partner search (dynasty.js preparePartner): origin, glade, seen
    bool searching = false, glade = false, seen = false;
    V2 origin{}, gladeAt{}, base{};
    Fixed retry{}, swim{}, retire{};
    int64_t lastYear = -1, hits = 0, fish = 0;
    Actor mother, cub[2], partner, visitor, pack[3];
    Nature nature;
    // gestures: 0 none, 1 mark, 2 roar, 3 pair, 4 swat, 5 climb lesson
    int64_t gesture = 0;
    Fixed gestureT{}, gestureLen{};
    V2 gestureAt{};
    Fixed gestureYaw{};                   // the heading the gesture turns to (dynasty.js signal.angle)
    // den.js approach() before a mark: walk from apFrom to apEnd while turning by apAngle over apDur seconds
    bool approaching = false;
    V2 apFrom{}, apEnd{};
    Fixed apYaw{}, apAngle{}, apDur{}, apT{};
    int64_t swatSide = -1, swatTarget = -1;   // -1 visitor, 0..2 pack index
    aiverse::lib::mechanics::MeleeState swat{};
};

inline void io(aiverse::Archive& a, Mark& m) { a(m.p, m.yaw); }
inline void io(aiverse::Archive& a, Ancestor& x) { a(x.name, x.winters, x.marks, x.kills, x.deeds); }
inline void io(aiverse::Archive& a, Actor& x) {
    a(x.role, x.active, x.onBark, x.b, x.entity, x.flee, x.rest, x.roar, x.staggerT, x.staggerDir, x.staggerSide, x.attackAt, x.attackCub);
    aiverse::lib::mechanics::io(a, x.leap);
    a(x.mob, x.patch, x.cycle, x.tree, x.treeR, x.treeT, x.task);
}
inline void io(aiverse::Archive& a, Nature& n) { a(n.seed, n.draw, n.year, n.outlook, n.last, n.bag, n.years, n.wait, n.kind, n.season, n.elapsed, n.duration, n.fire); }
inline void io(aiverse::Archive& a, Life::Deed& d) { a(d.year, d.fish, d.game, d.far, d.done); }
inline void io(aiverse::Archive& a, Life& l) {
    a(l.name, l.generation, l.winters, l.age, l.born, l.feeds, l.repelled, l.kills, l.deeds);
    a(l.paired, l.fished, l.swam, l.climbed, l.guarded, l.grown, l.contested, l.following, l.care, l.pressure, l.alert);
    a(l.cubs[0], l.cubs[1], l.marks, l.history, l.searching, l.glade, l.seen, l.origin, l.gladeAt, l.base, l.retry, l.swim, l.retire);
    a(l.lastYear, l.hits, l.fish, l.mother, l.cub[0], l.cub[1], l.partner, l.visitor, l.pack[0], l.pack[1], l.pack[2], l.nature);
    a(l.gesture, l.gestureT, l.gestureLen, l.gestureAt, l.gestureYaw, l.swatSide, l.swatTarget);
    a(l.approaching, l.apFrom, l.apEnd, l.apYaw, l.apAngle, l.apDur, l.apT);
    aiverse::lib::mechanics::io(a, l.swat);
    a(l.logs, l.deed);
}

inline std::string saveLife(Life l) {
    std::string bytes;
    aiverse::Archive a(&bytes);
    uint32_t version = kLifeVersion;
    a(version, l);
    return bytes;
}
inline bool loadLife(const std::string& bytes, Life& out) {
    aiverse::Archive a(bytes);
    uint32_t version = 0;
    Life l;
    a(version);
    if (version != kLifeVersion) return false;
    a(l);
    if (!a.ok() || a.remaining()) return false;
    out = std::move(l);
    return true;
}

// dynasty.js succeed(): the chosen cub becomes the hero, keeps the marks and the settlement, adds the parent to history.
inline Life succeed(const Life& l, int index) {
    Life child;
    child.name = l.cubs[index];
    child.generation = l.generation + 1;
    child.age = 2;
    child.marks = l.marks;
    child.history = l.history;
    child.history.push_back({l.name, l.winters, int64_t(l.marks.size()), l.kills, l.deeds});
    if (child.generation % 2 == 0) { child.cubs[0] = 3; child.cubs[1] = 4; }
    child.nature.seed = l.nature.seed + 1;
    child.lastYear = l.lastYear;
    child.hits = l.hits; child.fish = l.fish;
    child.base = l.base;
    child.logs = {std::string("Наследство рода — лагерь и метки. Предок — ") + kNames[l.name]};
    return child;
}

}  // namespace taiga::family
