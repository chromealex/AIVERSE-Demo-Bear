// taiga_wildlife (stage 3): game animals and the bear's catch, ported from docs/wildlife.js.
//
// - Hares are survival-ecology animals (EcologyAnimals.h): wander around a home, flee the bear (and a forest fire)
//   from a perceived threat. The policy decides; this module steers the bodies around trunks and water (Steer.h)
//   and hands the corrected poses back next tick.
// - Deer are one herd of herds-taming (HerdsTaming.h): a leader wandering between goals, members keeping cohesion,
//   panic that spreads when one deer sees the bear. In a "Миграция стад" year the herd's home drifts along the
//   migration heading of the original.
// - Animals live near the bear like the original's pool: placed 11..30 m away on dry clear ground, re-placed when
//   farther than 43 m, gone for 31 s after a catch; a poor harvest ("Неурожайный год") hides part of them.
// - The catch is wildlife.js catchAt/advanceHunt: prey inside the cone in front of the bear is grabbed after the
//   wind-up; at 0.48 s the meal goes to the survival module through the taiga_food_add mailbox.
//
// State: NativeState values/arrays plus the two policy states as versioned bytes (genre::save via storeBytes).
#include "TaigaBus.h"
#include "../family/Components.h"
#include "../journeys/Components.h"
#include "../core/Components.h"
#include "TaigaGround.h"
#include "../core/TaigaWorld.h"
#include "aiverselib/mechanics/EcologyAnimals.h"
#include "aiverselib/mechanics/HerdsTaming.h"
#include "aiverselib/mechanics/SurvivalPersistence.h"
#include "engine/mechanics/Persistence.h"
#include "engine/sim/CommonComponents.h"
#include "engine/game/Native.h"
#include <algorithm>
#include <memory>
#include <vector>
#include <stdexcept>

namespace {
using namespace aiverse;
using namespace aiverse::game;
namespace mech = aiverse::lib::mechanics;
using Mover = taiga::steer::Body;
using taiga::steer::fx;
using taiga::steer::V2;

constexpr int kHares = 9, kDeer = 4;                 // wildlife.js: 13 game animals, ids 9..12 are deer
constexpr int64_t kHareSpecies = 1, kDeerSpecies = 2, kHerd = 1;
constexpr int64_t kBearTarget = 1000, kFireTarget = 1001;   // perceived target ids (not animal ids)

// ---- ECS storage (registered persistent types, see setup): every piece of state sits on the entity it belongs to.
//   AnimalComponent  ("taiga.wildlife.animal") on one entity per pool animal (wildlife.js keeps hidden animals too):
//                    its id, cooldown after a catch, placement retry and draw counter. Its body is a unit while shown.
//   BodyComponent    ("taiga.wildlife.body") on the shown hare / deer unit: the animal id and gait phase.
//   EcologyComponent ("taiga.wildlife.ecology") on a hare unit: the engine's survival-ecology EcologyAnimal.
//   HerdComponent    ("taiga.wildlife.herd") on the herd entity: the engine's herds-taming Herd and its seed.
//   CatchComponent   ("taiga.wildlife.catch") on the bear: the catch in progress and the head turn.
constexpr int kSlotsN = 14;
struct AnimalComponent { int64_t id = 0, cool = 0, retry = 0, draw = 0; };   // cool / retry: Fixed raw seconds
struct BodyComponent { int64_t id = 0; Fixed phase{}; };
struct EcologyComponent { mech::EcologyAnimal a; };
struct HerdComponent { mech::Herd herd; uint64_t seed = 1; };
struct CatchComponent {
    int64_t hunt = 0, fishE = 0, huntSide = 0, huntHit = 0, huntFed = 0;
    int64_t huntT = 0, huntOffset = 0, huntSX = 0, huntSY = 0, huntSZ = 0, huntPX = 0, huntPY = 0, huntPZ = 0;
    int64_t huntRot = 0, huntYaw = 0, huntDepth = 0, focus = 0, look = 0;   // Fixed raw values
    bool moved = false; V2 last{};                                          // the bear has left its start
};
void io(aiverse::Archive& a, AnimalComponent& c) { a(c.id, c.cool, c.retry, c.draw); }
void io(aiverse::Archive& a, BodyComponent& c) { a(c.id, c.phase); }
void io(aiverse::Archive& a, EcologyComponent& c) { mech::io(a, c.a); }
void io(aiverse::Archive& a, HerdComponent& c) { mech::io(a, c.herd); a(c.seed); }
void io(aiverse::Archive& a, CatchComponent& c) {
    a(c.hunt, c.fishE, c.huntSide, c.huntHit, c.huntFed, c.huntT, c.huntOffset, c.huntSX, c.huntSY, c.huntSZ, c.huntPX, c.huntPY, c.huntPZ);
    a(c.huntRot, c.huntYaw, c.huntDepth, c.focus, c.look, c.moved, c.last);
}
// slot id -> its shown unit (from the BodyComponent pool)
struct Slots {
    Entity e[kSlotsN];
    Slots(Simulation& sim) {
        for (auto& x : e) x = kNullEntity;
        sim.world().eachExistingConst<BodyComponent>([&](Entity en, const BodyComponent& c) {
            if (c.id > 0 && c.id < kSlotsN && taiga::unitAlive(sim, en)) e[c.id] = en;
        });
    }
};
// The tick's working view: the engine mechanics' state assembled from the components, written back after the tick.
struct Wild {
    mech::EcologyAnimalState hares;
    mech::HerdState herd;
    int64_t cool[kSlotsN] = {}, retry[kSlotsN] = {}, draw[kSlotsN] = {};
    Entity animal[kSlotsN];
    Entity herdE = kNullEntity;
};
Wild gather(Simulation& sim) {
    Wild w;
    for (auto& x : w.animal) x = kNullEntity;
    auto& world = sim.world();
    world.eachExistingConst<AnimalComponent>([&](Entity e, const AnimalComponent& c) {
        if (c.id <= 0 || c.id >= kSlotsN) return;
        w.animal[c.id] = e; w.cool[c.id] = c.cool; w.retry[c.id] = c.retry; w.draw[c.id] = c.draw;
    });
    world.eachExistingConst<EcologyComponent>([&](Entity e, const EcologyComponent& c) {
        if (taiga::unitAlive(sim, e)) w.hares.animals[c.a.id] = c.a;
    });
    // the policies only need their clock to advance: one step per tick
    w.hares.initialized = w.herd.initialized = sim.tick() > 0;
    w.hares.lastTick = int64_t(sim.tick()) - 1; w.herd.lastTick = sim.tick() ? uint32_t(sim.tick() - 1) : 0;
    world.eachExistingConst<HerdComponent>([&](Entity e, const HerdComponent& c) {
        w.herdE = e; w.herd.herds[c.herd.id] = c.herd; w.herd.seed = c.seed;
    });
    return w;
}
void scatter(Simulation& sim, const Wild& w, const Slots& slots) {
    auto& world = sim.world();
    for (int id = 1; id < kSlotsN; ++id)
        if (w.animal[id] != kNullEntity) if (auto* c = world.tryGet<AnimalComponent>(w.animal[id])) { c->cool = w.cool[id]; c->retry = w.retry[id]; c->draw = w.draw[id]; }
    for (const auto& [id, a] : w.hares.animals) {
        if (id <= 0 || id >= kSlotsN || !taiga::unitAlive(sim, slots.e[id])) continue;
        const Entity e = slots.e[id];
        (world.has<EcologyComponent>(e) ? world.get<EcologyComponent>(e) : world.add<EcologyComponent>(e)).a = a;
    }
    if (w.herdE != kNullEntity)
        if (auto* c = world.tryGet<HerdComponent>(w.herdE)) { const auto it = w.herd.herds.find(c->herd.id); if (it != w.herd.herds.end()) c->herd = it->second; }
}
CatchComponent& catchOf(Simulation& sim, Entity bear) {
    auto& w = sim.world();
    return w.has<CatchComponent>(bear) ? w.get<CatchComponent>(bear) : w.add<CatchComponent>(bear);
}
bool isDeer(int id) { return id > kHares && id <= kHares + kDeer; }   // animal ids: 1..9 hares, 10..13 deer
constexpr int kFish = 99;                             // "hunt" id of a salmon of taiga_survival (entity in "fishE")
// wildlife.js hides ids 5..8 and 11, 12 (0-based) in a scarce year: hares 6..9 and the last two deer here.
bool scarceHidden(int id) { return (id >= 6 && id <= 9) || id >= 12; }
// wildlife.js: an animal avoids (and leaves) land whose hunting pressure exceeds 1.65 + .17 * its 0-based id.
aiverse::Real threshold(int id) { return taiga::steer::fx(165, 100) + taiga::steer::fx(17, 100) * (id - 1); }

mech::EcologyAnimalDefs hareDefs(int tickRate) {
    mech::EcologyAnimalDefs d;
    d.ticksPerHour = 60;
    d.boundsMin = {Fixed::fromInt(1), Fixed::fromInt(1)};
    d.boundsMax = {Fixed::fromInt(799), Fixed::fromInt(799)};
    mech::EcologyAnimalDef h;
    h.species = kHareSpecies;
    h.fears = {0};
    h.walkSpeed = fx(46, 100) / tickRate;             // wildlife.js: walk .46 m/s, escape 2.41 m/s inside 3.26 m
    h.runSpeed = fx(241, 100) / tickRate;
    h.fleeDistance = fx(326, 100);
    h.wanderRadius = fx(6);
    h.hungerPerTick = 0; h.grazeGain = 0; h.energyPerTick = 0; h.sleepBelow = 0;   // no meters: hares only wander and flee
    h.wanderTicks = 4 * tickRate;
    h.fleeCalmTicks = tickRate;                       // the original stops running once the bear is out of range
    h.fleeFrom = mech::Awareness::Suspicious;
    d.species[kHareSpecies] = h;
    return d;
}

mech::HerdConfig herdConfig(int tickRate) {
    mech::HerdConfig c;
    c.cohesionRadius = fx(4); c.spacing = fx(16, 10); c.wanderRadius = fx(18); c.arriveRadius = fx(2);
    c.fleeDistance = fx(40);
    c.panicTicks = uint32_t(3 * tickRate); c.wanderPauseTicks = uint32_t(6 * tickRate);
    c.ticksPerDay = 0x7fffffff;                       // no off-screen births: the pool is fixed like the original
    c.birthPerDayMicro = 0; c.deathPerDayMicro = 0;
    return c;
}

struct Bear { Entity e = kNullEntity; V2 p{}; Fixed y{}, yaw{}; };

class Wildlife final : public NativeModule {
public:
    void setup(GameCore& game, Simulation& sim, NativeState& st, const Json& config) const override {
        for (const char* t : {"hare", "deer"})
            if (game.rules().findType(config.getStr(t, t)) < 0) throw std::runtime_error(std::string("native module 'taiga_wildlife': unknown type '") + t + "'");
        st.values["hareType"] = game.rules().findType(config.getStr("hare", "hare"));
        st.values["deerType"] = game.rules().findType(config.getStr("deer", "deer"));
        st.values["seed"] = config.getInt("seed", 82);
        taiga::buildGround(game.mapData(), st);
        taiga::stage3::registerHunter(sim);
        sim.registerPersistentComponent<AnimalComponent>("taiga.wildlife.animal", 1);
        sim.registerPersistentComponent<BodyComponent>("taiga.wildlife.body", 1);
        sim.registerPersistentComponent<EcologyComponent>("taiga.wildlife.ecology", 1);
        sim.registerPersistentComponent<HerdComponent>("taiga.wildlife.herd", 1);
        sim.registerPersistentComponent<CatchComponent>("taiga.wildlife.catch", 1);
        auto& world = sim.world();
        for (int id = 1; id <= kHares + kDeer; ++id) world.add<AnimalComponent>(world.create(), AnimalComponent{id, 0, 0, 0});
        mech::HerdState herd;
        herd.seed = uint64_t(st.values["seed"]);
        mech::Herd h; h.id = kHerd; h.species = kDeerSpecies;
        for (int id = kHares + 1; id <= kHares + kDeer; ++id) h.members.push_back(id);
        h.home = {Fixed::fromInt(400), {}, Fixed::fromInt(400)};
        mech::addHerd(herd, h);
        world.add<HerdComponent>(world.create(), HerdComponent{herd.herds.at(kHerd), herd.seed});
    }

    void tick(GameCore& game, Simulation& sim, NativeState& st) const override {
        const int rate = int(sim.tickRate());
        const Fixed dt = Fixed::fromRatio(1, rate), now = Fixed::fromRatio(int64_t(sim.tick()), rate);
        Bear bear;
        bear.e = taiga::findBear(game, sim);
        if (const auto* t = bear.e == kNullEntity ? nullptr : sim.world().tryGet<Transform>(bear.e)) {
            bear.p = {t->pos.x, t->pos.z}; bear.y = t->pos.y; bear.yaw = t->yaw;
        } else return;
        taiga::MapGround ground(game, sim, st);
        auto& v = st.values;
        Wild res = gather(sim);
        auto& k = catchOf(sim, bear.e);
        Slots slots(sim);
        const bool started = taiga::bus::flag(game, sim, taiga::bus::kStarted) || k.moved;
        if (!k.moved && k.last != V2{} && k.last != bear.p) k.moved = true;
        k.last = bear.p;
        const taiga::stage3::Nature nat = taiga::stage3::nature(sim.world());   // taiga_family's events.js nature()
        const bool scarce = nat.outlook == 1;
        const bool migration = nat.outlook == 2;
        const bool fire = nat.incident == 2;
        const V2 fireAt{nat.fireX, nat.fireZ};
        const Fixed fireR = nat.fireR;

        // ---- pool: place, re-place, cool down, scarce years
        for (int id = 1; id <= kHares + kDeer; ++id) {
            const Entity e = slots.e[id];
            const bool alive = taiga::unitAlive(sim, e);
            const bool hidden = (scarce && scarceHidden(id)) || Fixed::fromRaw(res.cool[id]) > now || k.hunt == id;
            if (k.hunt == id) continue;
            if (hidden) { if (alive) { taiga::removeUnit(sim, e); slots.e[id] = kNullEntity; } continue; }
            if (alive) {
                const auto& t = sim.world().get<Transform>(e);
                if (taiga::steer::dist({t.pos.x, t.pos.z}, bear.p) <= fx(43)) continue;
                taiga::removeUnit(sim, e);
                slots.e[id] = kNullEntity;
            }
            if (Fixed::fromRaw(res.retry[id]) > now) continue;
            V2 at{};
            if (!place(game, sim, ground, bear.p, uint32_t(v["seed"]), id, uint32_t(res.draw[id]++), at)) {
                res.retry[id] = (now + fx(2) + fx(17, 100) * id).raw;
                continue;
            }
            const Entity u = game.spawn(sim, uint16_t(v[isDeer(id) ? "deerType" : "hareType"]), 0, Vec3{at.x, ground.height(at), at.y});
            sim.world().add<BodyComponent>(u, BodyComponent{id, Fixed{}});
            slots.e[id] = u;
            if (!isDeer(id)) {
                res.hares.animals.erase(id);
                mech::ecologyAddAnimal(hareDefs(rate), res.hares, id, kHareSpecies, 0, at);
            } else {
                auto& h = res.herd.herds[kHerd];
                bool anyAlive = false;
                for (int d = kHares + 1; d <= kHares + kDeer; ++d) anyAlive |= d != id && taiga::unitAlive(sim, slots.e[d]);
                if (!anyAlive) { h.home = {at.x, {}, at.y}; h.goal = h.home; }
                if (!std::binary_search(h.members.begin(), h.members.end(), int64_t(id))) {
                    h.members.insert(std::upper_bound(h.members.begin(), h.members.end(), int64_t(id)), id);
                }
            }
        }

        // ---- hares: survival-ecology decides, Steer.h walks
        {
            auto& hares = res.hares;
            const auto defs = hareDefs(rate);
            mech::EcologyAnimalInput in;
            for (auto it = hares.animals.begin(); it != hares.animals.end();) {
                const int id = int(it->first);
                const Entity e = slots.e[id];
                if (!taiga::unitAlive(sim, e) && k.hunt != id) { it = hares.animals.erase(it); continue; }
                if (const auto* t = sim.world().tryGet<Transform>(e)) in.poses[id] = {t->pos.x, t->pos.z};
                auto threat = [&](int64_t target, V2 at) {
                    mech::PerceivedTarget p; p.observer = id; p.target = target; p.level = mech::Awareness::Alert;
                    p.visibleNow = true; p.lastKnown = {at.x, {}, at.y}; p.lastKnownTick = sim.tick();
                    in.perceived.push_back(p);
                    in.facts[target] = {0, at};
                };
                if (started) threat(kBearTarget, bear.p);
                if (fire && fireR > Fixed{}) {
                    // A fire scares within radius + 4 m (wildlife.js): put the perceived source on the near rim edge.
                    const V2 at = in.poses.contains(id) ? in.poses[id] : bear.p;
                    const Fixed d = taiga::steer::dist(at, fireAt);
                    if (d < fireR + fx(4)) threat(kFireTarget, d > Fixed{} ? at + (fireAt - at) * (fx(1) / d) : fireAt);
                }
                ++it;
            }
            auto rep = mech::stepEcologyAnimals(defs, hares, int64_t(sim.tick()), in, sim.rng());
            if (rep) {
                for (auto& [id, a] : hares.animals) {
                    if (k.hunt == id) continue;
                    const Entity e = slots.e[id];
                    if (!taiga::unitAlive(sim, e)) continue;
                    Mover b = body(sim, e, int(id));
                    const bool flee = a.behavior == mech::EcologyBehavior::Flee;
                    Fixed pace = flee ? fx(241, 100) : (a.position == b.p ? Fixed{} : fx(46, 100));
                    V2 centre{};
                    if (!flee && pressure(game, sim, b.p, false, &centre, threshold(int(id))) > Fixed{}) {
                        // Hunted-out land: walk away from the area's centre at 1.37 m/s (wildlife.js "disturbed").
                        const V2 away = b.p - centre;
                        const Fixed len = away.length();
                        a.goal = b.p + (len > Fixed{} ? away * (fx(3) / len) : taiga::steer::forward(b.yaw) * fx(3));
                        pace = fx(137, 100);
                    }
                    taiga::steer::move(ground, b, a.goal, pace, dt, fx(3, 10), fx(4));
                    if (b.swim || !ground.inside(b.p, fx(2))) { b.p = sim.world().get<Transform>(e).pos.xz(); b.yaw = taiga::steer::wrap(b.yaw + fx(22, 100)); a.goal = b.p; }
                    a.position = b.p;
                    store(sim, e, b);
                }
            }
        }

        // ---- deer: herds-taming decides, Steer.h walks; migration moves the herd's home
        {
            auto& herd = res.herd;
            std::vector<mech::MemberFact> facts;
            auto& h = herd.herds[kHerd];
            std::vector<int64_t> members;
            for (int id = kHares + 1; id <= kHares + kDeer; ++id) {
                const Entity e = slots.e[id];
                if (!taiga::unitAlive(sim, e) || k.hunt == id) continue;
                members.push_back(id);
                const auto& t = sim.world().get<Transform>(e);
                mech::MemberFact f; f.id = id; f.position = t.pos;
                const V2 at{t.pos.x, t.pos.z};
                if (started && taiga::steer::dist(at, bear.p) < fx(74, 10)) { f.alarmed = true; f.threat = {bear.p.x, {}, bear.p.y}; }
                else if (fire && taiga::steer::dist(at, fireAt) < fireR + fx(4)) { f.alarmed = true; f.threat = {fireAt.x, {}, fireAt.y}; }
                facts.push_back(f);
            }
            h.members = members;
            if (h.members.empty()) h.leader = 0;
            else if (!std::binary_search(h.members.begin(), h.members.end(), h.leader)) h.leader = h.members.front();
            if (migration) {
                // wildlife.js: heading .84 + .58 sin(.024 t) radians at 1.37 m/s (+X = 0 rad, -Z = +90 degrees there).
                const Fixed a = taiga::steer::rad(840) + taiga::steer::rad(580) * taiga::steer::sinTurns(taiga::steer::rad(24) * now);
                const V2 dir{taiga::steer::cosTurns(a), -taiga::steer::sinTurns(a)};
                const V2 home = V2{h.home.x, h.home.z} + dir * (fx(137, 100) * dt);
                if (ground.inside(home, fx(8))) h.home = {home.x, {}, home.y};
            }
            if (auto rep = mech::stepHerds(herdConfig(rate), {}, herd, sim.tick(), facts, {})) {
                for (const auto& s : rep->steer) {
                    const int id = int(s.animal);
                    const Entity e = slots.e[id];
                    Mover b = body(sim, e, id);
                    V2 dir{s.direction.x, s.direction.z};
                    Fixed pace = s.fleeing ? fx(413, 100) * (migration ? fx(112, 100) : fx(1)) : s.speed * fx(274, 100);
                    V2 centre{};
                    if (!s.fleeing && pressure(game, sim, b.p, false, &centre, threshold(id)) > Fixed{}) {
                        const V2 away = b.p - centre;
                        const Fixed len = away.length();
                        if (len > Fixed{}) { dir = away * (fx(1) / len); pace = fx(137, 100); }
                    }
                    if (pace > Fixed{} && dir.lengthSq() > Fixed{}) taiga::steer::move(ground, b, b.p + dir * fx(3), pace, dt, Fixed{}, fx(4));
                    else taiga::steer::move(ground, b, b.p, Fixed{}, dt);
                    if (b.swim || !ground.inside(b.p, fx(2))) { b.p = sim.world().get<Transform>(e).pos.xz(); b.yaw = taiga::steer::wrap(b.yaw + fx(22, 100)); }
                    store(sim, e, b);
                }
            }
        }

        scent(game, sim, st, bear);
        hunt(game, sim, st, ground, bear, now, dt, started, scarce, res);
        scatter(sim, res, Slots(sim));
    }

    // kHookSpeed: the bear stands still through the whole catch (main.js zeroes the stick while p.hunt).
    uint32_t hooks() const override { return kHookSpeed; }
    void unitSpeed(GameCore&, Simulation& sim, const NativeState&, Entity e, Real&, Real& mul) const override {
        const auto* k = sim.world().tryGetConst<CatchComponent>(e);
        if (k && k->hunt) mul = Real{};
    }

    // Presentation for scripts/view/taiga.lua: the catch in progress and where the bear looks.
    Json viewSnapshot(GameCore& game, Simulation& sim, uint8_t) const override {
        const Entity bear = taiga::findBear(game, sim);
        const auto* k = bear == kNullEntity ? nullptr : sim.world().tryGetConst<CatchComponent>(bear);
        Json out = Json::object();
        if (!k) return out;
        auto real = [&](int64_t raw) { return Json::number(Real(Fixed::fromRaw(raw))); };
        out.set("bear", Json::string(std::to_string(bear.packed())));   // handle 0 is a valid entity
        out.set("focus", real(k->focus));
        out.set("look", real(k->look));
        if (const int id = int(k->hunt)) {
            Slots slots(sim);
            const Entity prey = id == kFish ? Entity::fromPacked(uint64_t(k->fishE)) : (id < kSlotsN ? slots.e[id] : kNullEntity);
            Json h = Json::object();
            h.set("prey", Json::string(std::to_string(prey.packed())));
            h.set("fish", Json::fromBool(id == kFish));
            if (id == kFish) h.set("depth", real(k->huntDepth));
            h.set("t", real(k->huntT));
            h.set("side", Json::number(k->huntSide));
            h.set("deer", Json::fromBool(isDeer(id)));
            h.set("finish", Json::number(Real(id == kFish ? fx(182, 100) : isDeer(id) ? fx(216, 100) : fx(181, 100))));
            out.set("hunt", h);
        }
        return out;
    }

private:
    // wildlife.js place(): 45 tries on a ring of 11..30 m around the bear, dry, off the bank, clear of trunks.
    static bool place(GameCore& game, Simulation& sim, const taiga::MapGround& ground, V2 bear, uint32_t seed, int id, uint32_t draw, V2& out) {
        std::vector<taiga::steer::Circle> near;
        for (int n = 0; n < 45; ++n) {
            const auto h1 = taiga::steer::hash(seed, uint64_t(id) * 977 + draw, uint64_t(n) * 2);
            const auto h2 = taiga::steer::hash(seed, uint64_t(id) * 977 + draw, uint64_t(n) * 2 + 1);
            const Fixed angle = taiga::steer::unit(h1), r = fx(11) + taiga::steer::unit(h2) * 19;
            const V2 q = bear + taiga::steer::forward(angle) * r;
            if (!ground.inside(q, fx(3)) || ground.wet(q)) continue;
            if (pressure(game, sim, q, false) > threshold(id)) continue;   // hunted-out land stays empty
            near.clear(); ground.near(q, near);
            bool clear = true;
            for (const auto& o : near) if (taiga::steer::clearance(o, q) < fx(71, 100)) { clear = false; break; }
            if (!clear) continue;
            out = q;
            return true;
        }
        return false;
    }
    static Mover body(Simulation& sim, Entity e, int id) {
        Mover b;
        const auto& t = sim.world().get<Transform>(e);
        b.p = {t.pos.x, t.pos.z}; b.y = t.pos.y; b.yaw = t.yaw;
        if (const auto* c = sim.world().tryGetConst<BodyComponent>(e)) b.phase = c->phase;
        b.size = isDeer(id) ? fx(15, 10) : fx(6, 10);
        return b;
    }
    static void store(Simulation& sim, Entity e, const Mover& b) {
        if (auto* c = sim.world().tryGet<BodyComponent>(e)) c->phase = b.phase;
        taiga::placeUnit(sim, e, b);
    }

    // wildlife.js catchAt() + advanceHunt() + huntPose(): grab inside the front cone, pull the prey to the paw on the
    // grab curve, turn it across the muzzle, feed at 0.48 s; the view (viewSnapshot) rolls it over and fades it out.
    // The bear stands still for the whole catch (main.js: no stick input while p.hunt), see unitSpeed().
    static void hunt(GameCore& game, Simulation& sim, NativeState&, const taiga::MapGround& ground, const Bear& bear,
                     Fixed now, Fixed dt, bool started, bool scarce, Wild& res) {
        auto& v = catchOf(sim, bear.e);
        Slots slots(sim);
        const Fixed size = bearSize(game, sim);
        if (v.hunt) {
            const int id = int(v.hunt);
            const Fixed t = Fixed::fromRaw(v.huntT) + dt;
            v.huntT = t.raw;
            const bool deer = isDeer(id), fish = id == kFish;
            const Fixed finish = fish ? fx(182, 100) : deer ? fx(216, 100) : fx(181, 100), wind = fish ? fx(59, 100) : fx(52, 100);
            const Entity e = fish ? Entity::fromPacked(uint64_t(v.fishE)) : slots.e[id];
            const Fixed yaw = Fixed::fromRaw(v.huntYaw);
            if (!v.huntHit) {
                // The contact point follows the paw until the strike lands (t >= 0), then stays.
                const Fixed reach = (deer ? fx(126, 100) : fx(111, 100)) * size;
                const V2 point = bear.p + taiga::steer::forward(yaw) * reach + taiga::steer::right(yaw) * Fixed::fromRaw(v.huntOffset);
                v.huntPX = point.x.raw; v.huntPZ = point.y.raw;
                if (fish) {
                    const double wx = taiga::toWorldX(point.x.toDouble()), wz = taiga::toWorldZ(point.y.toDouble());
                    auto* rt = taiga::terrain(sim);
                    v.huntPY = taiga::real(taiga::geo::waterY(wx, wz, now.toDouble(), rt ? rt->surge : 0)).raw;
                    // h.depth: how far the muzzle reaches down to the water (bear.js bite / lift)
                    v.huntDepth = aiverse::fxClamp(((bear.y - Fixed::fromRaw(v.huntPY)) / size + fx(68, 100)) * fx(178, 100), fx(9, 100), fx(1)).raw;
                }
                if (t >= Fixed{}) v.huntHit = 1;
            }
            // wildlife.js eat(): refused (retried next tick) while a meal runs or the bear climbs
            if (!v.huntFed && t >= fx(48, 100) && !taiga::bus::flag(game, sim, taiga::bus::kMeal) && !climbing(sim, bear.e)) {
                v.huntFed = 1;
                const Fixed yield = taiga::stage3::dynasty(sim.world(), bear.e).yield;
                const Fixed before = taiga::bus::get(game, sim, taiga::bus::kFood);
                auto notice = [&](const char* name, Fixed gain) {   // state.notice for 2.55 s: the satiety actually gained
                    const Fixed got = aiverse::fxMin(fx(100), before + gain) - before;
                    game.postMessage(sim, 1, std::string(name) + "   +" + std::to_string((got + fx(1, 2)).floorInt()) + "% сытости", {}, 2.55f);
                };
                if (fish) {   // wildlife.js eat('fish'): 26 (34 in a salmon run, from stage 2) x yield; stage 2 counts it
                    const Fixed base = taiga::bus::get(game, sim, taiga::bus::kFishFood);
                    const Fixed gain = (base > Fixed{} ? base : fx(26)) * (yield > Fixed{} ? yield : fx(1));
                    taiga::bus::add(game, sim, taiga::bus::kFoodAdd, gain);
                    notice("Лосось", gain);
                    game.setVar(sim, taiga::bus::kFishCaught, Fixed::fromInt(v.fishE + 1));
                    sim.emit({kEvNative, 1, bear.e, e, 3, Vec3{bear.p.x, bear.y, bear.p.y}});   // 3 salmon caught
                } else {
                const Fixed amount = (deer ? fx(46) : fx(29)) * (yield > Fixed{} ? yield : fx(1)) * (scarce ? fx(72, 100) : fx(1));
                taiga::bus::add(game, sim, taiga::bus::kFoodAdd, amount);
                hunter(sim, bear.e).game += 1;
                notice(deer ? "Олень" : "Заяц", amount);
                sim.emit({kEvNative, 1, bear.e, e, deer ? 2 : 1, Vec3{bear.p.x, bear.y, bear.p.y}});   // value: 1 hare, 2 deer caught
                }
            }
            if (t >= finish && fish) {   // stage 2 hides the salmon and starts its 17 s cooldown
                v.hunt = 0; v.fishE = int64_t(kNullEntity.packed());
                game.setVar(sim, taiga::bus::kFishHunt, Fixed{});
                hold(sim, bear.e).hunting = false;
                return;
            }
            if (t >= finish) {
                taiga::removeUnit(sim, e);
                res.cool[id] = (now + fx(31)).raw;
                v.hunt = 0;
                hold(sim, bear.e).hunting = false;
                return;
            }
            if (taiga::unitAlive(sim, e)) {
                // grab = smooth(-wind, 0, t): from where the prey stood to the contact point, turning to
                // bear yaw - side * (1.36 hare / 1.12 deer) rad.
                const Fixed grab = taiga::steer::smooth(-wind, Fixed{}, t);
                const V2 from{Fixed::fromRaw(v.huntSX), Fixed::fromRaw(v.huntSZ)}, to{Fixed::fromRaw(v.huntPX), Fixed::fromRaw(v.huntPZ)};
                const Fixed rot = Fixed::fromRaw(v.huntRot), side = v.huntSide < 0 ? fx(-1) : fx(1);
                const Fixed goal = yaw - side * taiga::steer::rad(fish ? 910 : deer ? 1120 : 1360);
                if (fish) {
                    // the salmon slides from its water line to the contact point (waterY) and sinks .088 m with the grab
                    auto& tr = sim.world().get<Transform>(e);
                    const V2 q = from + (to - from) * grab;
                    const Fixed y0 = Fixed::fromRaw(v.huntSY), y1 = Fixed::fromRaw(v.huntPY);
                    tr.prevPos = tr.pos;
                    tr.pos = Vec3{q.x, y0 + (y1 - y0) * grab - fx(88, 1000) * grab, q.y};
                    tr.yaw = taiga::steer::wrap(rot + taiga::steer::turn(rot, goal) * grab);
                } else {
                Mover b = body(sim, e, id);
                b.p = from + (to - from) * grab;
                b.y = ground.height(b.p);
                b.yaw = taiga::steer::wrap(rot + taiga::steer::turn(rot, goal) * grab);
                store(sim, e, b);
                }
            }
            return;
        }
        // Where the bear looks (wildlife.js focus / look): the nearest animal in a wide cone ahead turns the head.
        Fixed focus{}, look{}, nearest = fx(1000);
        const V2 f = taiga::steer::forward(bear.yaw), r = taiga::steer::right(bear.yaw);
        const bool blocked = !started || taiga::bus::flag(game, sim, taiga::bus::kSleeping) || taiga::bus::flag(game, sim, taiga::bus::kLost) ||
                             held(sim, bear.e).gesture || climbing(sim, bear.e) ||
                             taiga::bus::flag(game, sim, taiga::bus::kMeal);
        const Fixed food = taiga::bus::get(game, sim, taiga::bus::kFood);
        const bool sharing = taiga::stage3::dynasty(sim.world(), bear.e).sharing;
        const bool full = !sharing && food > fx(85) && taiga::stage3::hunter(sim.world(), bear.e).game > 0;
        const Fixed skill = fx(1) + fx(6, 100) * skillOf(sim, bear.e, taiga::stage4::kSkillHunting);
        int best = 0; Fixed bestFront = fx(1000), bestSide{};
        for (int id = 1; id <= kHares + kDeer; ++id) {
            const Entity e = slots.e[id];
            if (!taiga::unitAlive(sim, e)) continue;
            const auto& t = sim.world().get<Transform>(e);
            const V2 d = V2{t.pos.x, t.pos.z} - bear.p;
            const Fixed front = d.dot(f), side = d.dot(r);
            if (blocked || full) continue;
            if (front > fx(35, 100) && front < fx(5) && aiverse::fxAbs(side) < fx(77, 100) * front + fx(23, 100) && front < nearest) {
                nearest = front;
                focus = fx(1) - taiga::steer::smooth(fx(16, 10), fx(5), front);
                const Fixed a = aiverse::fxAtan2Turns(side, front);
                look = aiverse::fxClamp(a, -taiga::steer::rad(570), taiga::steer::rad(570)) * focus;
            }
            if (front < fx(19, 100) || front > fx(155, 100) || aiverse::fxAbs(side) > fx(58, 100) * skill) continue;
            if (aiverse::fxAbs(t.pos.y - bear.y) > fx(101, 100)) continue;
            if (!taiga::steer::lineClear(ground, bear.p, bear.p + d * fx(7, 10), fx(3, 100), 3)) continue;
            if (front < bestFront) { bestFront = front; best = id; bestSide = side; }
        }
        // Salmon of taiga_survival (alive units of type "salmon" are the visible fish): wildlife.js catchAt(p, a, 'fish').
        Entity bestFish = kNullEntity;
        if (const int type = game.rules().findType("salmon"); type >= 0 && !blocked) {
            const Fixed fishCount = taiga::bus::get(game, sim, taiga::bus::kFish);
            const bool fullFish = !sharing && !tripFish(sim, bear.p) &&
                                  food > fx(85) && fishCount > Fixed{};
            auto* rt = taiga::terrain(sim);
            const double bx = taiga::toWorldX(bear.p.x.toDouble()), bz = taiga::toWorldZ(bear.p.y.toDouble());
            const bool shore = !rt || taiga::geo::bankDistance(bx, bz) <= .94 || rt->flooded(bx, bz);
            for (const Entity e : game.unitsOf(sim, 0, type)) {
                if (fullFish || !taiga::unitAlive(sim, e)) continue;
                if (sim.world().get<Unit>(e).flags & kUnitHidden) continue;   // stage 2 hides fish under ice, on cooldown, far away
                const auto& t = sim.world().get<Transform>(e);
                const V2 d = V2{t.pos.x, t.pos.z} - bear.p;
                const Fixed front = d.dot(f), side = d.dot(r);
                if (front > fx(35, 100) && front < fx(5) && aiverse::fxAbs(side) < fx(77, 100) * front + fx(23, 100) && front < nearest) {
                    nearest = front;
                    focus = fx(1) - taiga::steer::smooth(fx(16, 10), fx(5), front);
                    look = aiverse::fxClamp(aiverse::fxAtan2Turns(side, front), -taiga::steer::rad(570), taiga::steer::rad(570)) * focus;
                }
                if (front < fx(19, 100) || front > fx(183, 100) || aiverse::fxAbs(side) > fx(76, 100) * skill) continue;
                if (aiverse::fxAbs(t.pos.y - bear.y) > fx(101, 100) || !shore) continue;
                if (rt && rt->ice(bx + d.x.toDouble() * .7, bz + d.y.toDouble() * .7) > .24) continue;
                if (!taiga::steer::lineClear(ground, bear.p, bear.p + d * fx(7, 10), fx(3, 100), 3)) continue;
                if (front < bestFront) { bestFront = front; best = kFish; bestSide = side; bestFish = e; }
            }
        }
        const Fixed k = taiga::steer::blend(fx(8), dt);
        v.focus = taiga::steer::damp(Fixed::fromRaw(v.focus), focus, fx(8), dt).raw;
        v.look = (Fixed::fromRaw(v.look) + (look - Fixed::fromRaw(v.look)) * k).raw;
        if (!best) return;
        const Entity e = best == kFish ? bestFish : slots.e[best];
        const auto& t = sim.world().get<Transform>(e);
        v.hunt = best;
        v.huntT = (best == kFish ? -fx(59, 100) : -fx(52, 100)).raw;   // wind-up before contact
        if (best == kFish) {
            v.fishE = int64_t(e.packed()); v.huntSY = t.pos.y.raw; v.huntPY = t.pos.y.raw;
            game.setVar(sim, taiga::bus::kFishHunt, Fixed::fromInt(int64_t(e.packed()) + 1));
        }
        v.huntFed = 0; v.huntHit = 0;
        v.huntSide = bestSide < Fixed{} ? -1 : 1;
        v.huntOffset = aiverse::fxClamp(bestSide, fx(-31, 100), fx(31, 100)).raw;
        v.huntSX = t.pos.x.raw; v.huntSZ = t.pos.z.raw; v.huntRot = t.yaw.raw;
        v.huntYaw = bear.yaw.raw;
        hold(sim, bear.e).hunting = true;
    }

    // wildlife.js state.scent: the nearest visible salmon (stage 2 publishes it) or game animal within the nose.
    static void scent(GameCore& game, Simulation& sim, NativeState&, const Bear& bear) {
        Slots slots(sim);
        const auto* kc = sim.world().tryGetConst<CatchComponent>(bear.e);
        const int64_t hunting = kc ? kc->hunt : 0;
        Fixed nose = fx(15) + fx(4) * skillOf(sim, bear.e, taiga::stage4::kSkillScent);
        int kind = 0; V2 at{};
        if (taiga::bus::flag(game, sim, taiga::bus::kFishNear)) {
            const V2 q{taiga::bus::get(game, sim, taiga::bus::kFishNearX), taiga::bus::get(game, sim, taiga::bus::kFishNearZ)};
            const Fixed d = taiga::steer::dist(q, bear.p);
            if (d < nose) { nose = d; kind = 3; at = q; }
        }
        for (int id = 1; id <= kHares + kDeer; ++id) {
            const Entity e = slots.e[id];
            if (!taiga::unitAlive(sim, e) || hunting == id) continue;
            const auto& t = sim.world().get<Transform>(e);
            const V2 q{t.pos.x, t.pos.z};
            const Fixed d = taiga::steer::dist(q, bear.p);
            if (d < nose) { nose = d; kind = isDeer(id) ? 2 : 1; at = q; }
        }
        auto& h = hunter(sim, bear.e);
        h.scentKind = kind;
        h.scentX = at.x;
        h.scentZ = at.y;
    }

    // Stage 1's bear: hold flags (BearHold; this module writes `hunting`) and the controller's climb (BearMotion).
    static taiga::BearHold& hold(Simulation& sim, Entity bear) {
        auto* h = sim.world().tryGet<taiga::BearHold>(bear);
        return h ? *h : sim.world().add<taiga::BearHold>(bear);
    }
    static taiga::BearHold held(Simulation& sim, Entity bear) {
        const auto* h = sim.world().tryGetConst<taiga::BearHold>(bear);
        return h ? *h : taiga::BearHold{};
    }
    static bool climbing(Simulation& sim, Entity bear) {
        const auto* m = sim.world().tryGetConst<taiga::BearMotion>(bear);
        return m && taiga::climbKind(m->ctl.p) != 0;
    }
    // Stage 4 (journeys/Components.h): skill levels on the bear; journeys.js s.tripFish = on the falls trail
    // within 9 m of its spot.
    static int skillOf(Simulation& sim, Entity bear, int id) {
        const auto* s = sim.world().tryGetConst<taiga::stage4::Skills>(bear);
        return s ? s->level[id] : 0;
    }
    static bool tripFish(Simulation& sim, V2 at) {
        const auto* t = sim.world().resourceConst<taiga::stage4::Trip>();
        return t && t->trail == 0 && taiga::steer::dist(V2{t->x, t->z}, at) < fx(9);
    }
    static taiga::stage3::Hunter& hunter(Simulation& sim, Entity bear) {
        auto* h = sim.world().tryGet<taiga::stage3::Hunter>(bear);
        return h ? *h : sim.world().add<taiga::stage3::Hunter>(bear);
    }

    static Fixed bearSize(GameCore& game, Simulation& sim) {
        const Entity bear = taiga::findBear(game, sim);
        const Fixed s = bear == kNullEntity ? Fixed{} : taiga::stage3::dynasty(sim.world(), bear).size;
        return s > Fixed{} ? s : fx(1);
    }

    // journeys.js pressure(): the strongest catch load of the kind (fish or game) around a point, fading 27..46 m.
    static Fixed pressure(GameCore&, Simulation& sim, V2 at, bool fish, V2* centre = nullptr, Fixed above = fx(1000)) {
        Fixed peak{};
        // stage 4's hunt_area entities (journeys/Components.h HuntArea), in atlas.areas order, at their Transform
        struct Area { int64_t order; V2 q; Fixed load; };
        std::vector<Area> areas;
        sim.world().eachExistingConst<taiga::stage4::HuntArea>([&](Entity e, const taiga::stage4::HuntArea& a) {
            const auto* t = sim.world().tryGetConst<Transform>(e);
            if (t && a.fish == fish) areas.push_back({a.order, {t->pos.x, t->pos.z}, a.load});
        });
        std::sort(areas.begin(), areas.end(), [](const Area& a, const Area& b) { return a.order < b.order; });
        for (const auto& [order, q, load] : areas) {
            const Fixed d = taiga::steer::dist(q, at);
            // wildlife.js "disturbed": the first area over the animal's threshold within 42 m.
            if (centre && load > above && d < fx(42)) { *centre = q; return load; }
            if (d < fx(46)) peak = aiverse::fxMax(peak, load * aiverse::fxMin(fx(1), (fx(46) - d) / 19));
        }
        return centre ? Fixed{} : peak;
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaWildlife() { return std::make_unique<Wildlife>(); }
