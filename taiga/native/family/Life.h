// The bear lineage of Тайга (docs/dynasty.js founder/succeed + events.js nature state), as one saved record.
// Kept in the ECS World (see "ECS storage" below); the field order of each io() is its save format.
#pragma once
#include "../wildlife/Steer.h"
#include "engine/core/Archive.h"
#include "engine/mechanics/Melee.h"
#include "engine/mechanics/MobBehaviour.h"
#include "engine/mechanics/Persistence.h"
#include "engine/sim/CommonComponents.h"
#include "engine/sim/Simulation.h"
#include "engine/game/Components.h"
#include <algorithm>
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

// Names of the heirs (dynasty.js: odd generations get Искра and Кедр, even ones Роса and Гром).
inline const char* const kNames[] = {"Бурый", "Искра", "Кедр", "Роса", "Гром"};

struct Mark { V2 p{}; Fixed yaw{}; uint64_t tree = 0; };   // tree: Entity::packed() of the marked forest entity (0: none)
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
    uint64_t markTree = 0;                    // the tree entity of a mark gesture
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

// ---- ECS storage (registered with Simulation::registerPersistentComponent / Resource in setup).
// Life is the tick's working view; its parts live in the World:
//   LineageComponent (component "taiga.family.lineage") on the bear: the dynasty (name, lessons, ancestors,
//                    chronicle, marks, partner search, the year's nature) and the bear's start / tree scan,
//   ActorComponent   (component "taiga.family.actor") on every cub / mother / partner / wolf unit: its role, slot and
//                    behaviour; position and heading are the unit's Transform,
//   GestureComponent (component "taiga.family.gesture") on the bear: mark / roar / pair / swat and the approach,
//   MarkComponent    (component "taiga.family.mark") on a marked tree entity (stage 1's forest): its order and the
//                    side the bear scratched it from. Life.marks is the ordered view of these.
enum Slot : int64_t { kSlotMother = 0, kSlotCub0, kSlotCub1, kSlotPartner, kSlotVisitor, kSlotPack0, kSlotPack1, kSlotPack2, kSlots };
inline Actor& slot(Life& l, int64_t i) {
    switch (i) {
        case kSlotMother: return l.mother; case kSlotCub0: return l.cub[0]; case kSlotCub1: return l.cub[1];
        case kSlotPartner: return l.partner; case kSlotVisitor: return l.visitor;
        default: return l.pack[std::clamp<int64_t>(i - kSlotPack0, 0, 2)];
    }
}
struct LineageComponent {
    Life l;                       // actor slots and gesture fields are not part of it (see the components)
    bool moved = false;           // the bear has left its start (calendar not yet running)
    V2 last{};                    // the bear's position last tick
    bool treeHas = false; V2 tree{}; Fixed treeR{};   // dynasty.js scanTrees() result
    uint64_t treeE = 0;                               // its forest entity
};
inline void io(aiverse::Archive& a, LineageComponent& r) {
    Life& l = r.l;
    a(l.name, l.generation, l.winters, l.age, l.born, l.feeds, l.repelled, l.kills, l.deeds);
    a(l.paired, l.fished, l.swam, l.climbed, l.guarded, l.grown, l.contested, l.following, l.care, l.pressure, l.alert);
    a(l.cubs[0], l.cubs[1], l.history, l.searching, l.glade, l.seen, l.origin, l.gladeAt, l.base, l.retry, l.swim, l.retire);
    a(l.lastYear, l.hits, l.fish, l.nature, l.logs, l.deed);
    a(r.moved, r.last, r.treeHas, r.tree, r.treeR, r.treeE);
}
struct ActorComponent { int64_t slot = 0; Actor a; };
inline void io(aiverse::Archive& a, ActorComponent& c) {
    Actor& x = c.a;
    a(c.slot, x.role, x.onBark, x.b.y, x.b.phase, x.b.gait, x.b.run, x.b.size, x.b.swim);
    a(x.flee, x.rest, x.roar, x.staggerT, x.staggerDir, x.staggerSide, x.attackAt, x.attackCub);
    aiverse::lib::mechanics::io(a, x.leap);
    a(x.mob, x.patch, x.cycle, x.tree, x.treeR, x.treeT, x.task);
}
struct MarkComponent { int64_t order = 0; Fixed yaw{}; };
inline void io(aiverse::Archive& a, MarkComponent& m) { a(m.order, m.yaw); }
// On the bear: the keys of this module's command (game.json topDown.moduleActions, command 32771: param 0 swat E,
// 1 interact F, 2 call H) pressed since the last tick; the tick reads and clears them.
struct KeysComponent { bool swat = false, interact = false, call = false; };
inline void io(aiverse::Archive& a, KeysComponent& k) { a(k.swat, k.interact, k.call); }
struct GestureComponent {
    int64_t gesture = 0;
    uint64_t markTree = 0;        // the tree entity a mark gesture scratches
    Fixed gestureT{}, gestureLen{}, gestureYaw{};
    V2 gestureAt{};
    bool approaching = false;
    V2 apFrom{}, apEnd{};
    Fixed apYaw{}, apAngle{}, apDur{}, apT{};
    int64_t swatSide = -1, swatTarget = -1;
    aiverse::lib::mechanics::MeleeState swat{};
};
inline void io(aiverse::Archive& a, GestureComponent& g) {
    a(g.gesture, g.gestureT, g.gestureLen, g.gestureYaw, g.gestureAt, g.approaching, g.apFrom, g.apEnd, g.apYaw, g.apAngle, g.apDur, g.apT);
    a(g.swatSide, g.swatTarget, g.markTree);
    aiverse::lib::mechanics::io(a, g.swat);
}
inline void toGesture(const Life& l, GestureComponent& g) {
    g.gesture = l.gesture; g.gestureT = l.gestureT; g.gestureLen = l.gestureLen; g.gestureYaw = l.gestureYaw; g.gestureAt = l.gestureAt;
    g.approaching = l.approaching; g.apFrom = l.apFrom; g.apEnd = l.apEnd; g.apYaw = l.apYaw; g.apAngle = l.apAngle; g.apDur = l.apDur; g.apT = l.apT;
    g.swatSide = l.swatSide; g.swatTarget = l.swatTarget; g.swat = l.swat; g.markTree = l.markTree;
}
inline void fromGesture(const GestureComponent& g, Life& l) {
    l.gesture = g.gesture; l.gestureT = g.gestureT; l.gestureLen = g.gestureLen; l.gestureYaw = g.gestureYaw; l.gestureAt = g.gestureAt;
    l.approaching = g.approaching; l.apFrom = g.apFrom; l.apEnd = g.apEnd; l.apYaw = g.apYaw; l.apAngle = g.apAngle; l.apDur = g.apDur; l.apT = g.apT;
    l.swatSide = g.swatSide; l.swatTarget = g.swatTarget; l.swat = g.swat; l.markTree = g.markTree;
}

// Registers the module's ECS types (setup, before any save is read).
inline void registerTypes(aiverse::Simulation& sim) {
    sim.registerPersistentComponent<LineageComponent>("taiga.family.lineage", 1);
    sim.registerPersistentComponent<ActorComponent>("taiga.family.actor", 1);
    sim.registerPersistentComponent<GestureComponent>("taiga.family.gesture", 1);
    sim.registerPersistentComponent<MarkComponent>("taiga.family.mark", 1);
    sim.registerPersistentComponent<KeysComponent>("taiga.family.keys", 1);
}
// The tick's working view from the World: the lineage resource, every unit with an ActorComponent in its slot
// (position and heading from its Transform) and the bear's gesture.
inline Life gatherLife(aiverse::Simulation& sim, aiverse::Entity bear) {
    auto& w = sim.world();
    const auto* r = bear == aiverse::kNullEntity ? nullptr : w.tryGetConst<LineageComponent>(bear);
    Life l = r ? r->l : Life{};
    for (int64_t i = 0; i < kSlots; ++i) slot(l, i) = Actor{};
    w.eachExistingConst<ActorComponent>([&](aiverse::Entity e, const ActorComponent& c) {
        const auto* u = w.tryGetConst<aiverse::game::Unit>(e);
        const auto* t = w.tryGetConst<aiverse::Transform>(e);
        if (!u || !t || u->hp <= aiverse::Real{} || c.slot < 0 || c.slot >= kSlots) return;
        Actor& a = slot(l, c.slot);
        a = c.a;
        a.entity = e.packed(); a.active = true;
        a.b.p = {t->pos.x, t->pos.z}; a.b.yaw = t->yaw;
    });
    if (const auto* g = bear == aiverse::kNullEntity ? nullptr : w.tryGetConst<GestureComponent>(bear)) fromGesture(*g, l);
    std::vector<std::pair<int64_t, Mark>> marks;
    w.eachExistingConst<MarkComponent>([&](aiverse::Entity e, const MarkComponent& m) {
        const auto* t = w.tryGetConst<aiverse::Transform>(e);
        if (t) marks.push_back({m.order, Mark{{t->pos.x, t->pos.z}, m.yaw, e.packed()}});
    });
    std::stable_sort(marks.begin(), marks.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    l.marks.clear();
    for (auto& [o, m] : marks) l.marks.push_back(m);
    return l;
}
// Writes the view back: the lineage resource, each live actor's component (its unit was synced before), the gesture.
inline void storeLife(aiverse::Simulation& sim, aiverse::Entity bear, const Life& l) {
    auto& w = sim.world();
    if (bear == aiverse::kNullEntity || !w.alive(bear)) return;
    auto* r = w.tryGet<LineageComponent>(bear);
    if (!r) r = &w.add<LineageComponent>(bear);
    r->l = l;
    for (int64_t i = 0; i < kSlots; ++i) slot(r->l, i) = Actor{};
    fromGesture(GestureComponent{}, r->l);
    for (int64_t i = 0; i < kSlots; ++i) {
        Life& view = const_cast<Life&>(l);
        const Actor& a = slot(view, i);
        if (!a.entity) continue;
        const aiverse::Entity e = aiverse::Entity::fromPacked(a.entity);
        if (!w.alive(e)) continue;
        if (!a.active) { w.remove<ActorComponent>(e); continue; }
        auto& c = w.has<ActorComponent>(e) ? w.get<ActorComponent>(e) : w.add<ActorComponent>(e);
        c.slot = i; c.a = a; c.a.entity = 0;
    }
    auto& g = w.has<GestureComponent>(bear) ? w.get<GestureComponent>(bear) : w.add<GestureComponent>(bear);
    toGesture(l, g);
    // marks: exactly the trees of l.marks carry a MarkComponent, in their order
    std::vector<aiverse::Entity> drop;
    w.eachExistingConst<MarkComponent>([&](aiverse::Entity e, const MarkComponent&) {
        bool kept = false;
        for (const auto& m : l.marks) kept |= m.tree == e.packed();
        if (!kept) drop.push_back(e);
    });
    for (auto e : drop) w.remove<MarkComponent>(e);
    for (size_t i = 0; i < l.marks.size(); ++i) {
        const aiverse::Entity e = aiverse::Entity::fromPacked(l.marks[i].tree);
        if (!l.marks[i].tree || !w.alive(e)) continue;
        auto& m = w.has<MarkComponent>(e) ? w.get<MarkComponent>(e) : w.add<MarkComponent>(e);
        m.order = int64_t(i); m.yaw = l.marks[i].yaw;
    }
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
