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
#include "TaigaGround.h"
#include "../core/TaigaWorld.h"
#include "aiverselib/mechanics/EcologyAnimals.h"
#include "aiverselib/mechanics/HerdsTaming.h"
#include "aiverselib/mechanics/SurvivalPersistence.h"
#include "engine/mechanics/Persistence.h"
#include "engine/sim/CommonComponents.h"
#include <memory>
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

std::string key(const char* what, int id) { return std::string(what) + std::to_string(id); }
bool isDeer(int id) { return id > kHares; }          // animal ids: 1..9 hares, 10..13 deer
// wildlife.js hides ids 5..8 and 11, 12 (0-based) in a scarce year: hares 6..9 and the last two deer here.
bool scarceHidden(int id) { return (id >= 6 && id <= 9) || id >= 12; }

mech::EcologyAnimalDefs hareDefs(int tickRate) {
    mech::EcologyAnimalDefs d;
    d.ticksPerHour = 60;
    d.boundsMin = {Fixed::fromInt(1), Fixed::fromInt(1)};
    d.boundsMax = {Fixed::fromInt(191), Fixed::fromInt(191)};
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

template <class S> S loadState(const NativeState& st, const char* k) {
    S s;
    if (auto bytes = lib::runtime::loadBytes(st, k)) mech::load(*bytes, s);
    return s;
}
template <class S> void storeState(NativeState& st, const char* k, const S& s) {
    const auto bytes = mech::save(s);
    if (!bytes.empty()) lib::runtime::storeBytes(st, k, bytes);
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
        mech::EcologyAnimalState hares;
        storeState(st, "hares", hares);
        mech::HerdState herd;
        herd.seed = uint64_t(st.values["seed"]);
        mech::Herd h; h.id = kHerd; h.species = kDeerSpecies;
        for (int id = kHares + 1; id <= kHares + kDeer; ++id) h.members.push_back(id);
        h.home = {Fixed::fromInt(64), {}, Fixed::fromInt(96)};
        mech::addHerd(herd, h);
        storeState(st, "herd", herd);
        (void)sim;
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
        const bool started = taiga::bus::flag(game, sim, taiga::bus::kStarted) || v["moved"];
        if (!v["moved"] && v.contains("lastX") && (Fixed::fromRaw(v["lastX"]) != bear.p.x || Fixed::fromRaw(v["lastZ"]) != bear.p.y)) v["moved"] = 1;
        v["lastX"] = bear.p.x.raw; v["lastZ"] = bear.p.y.raw;
        const bool scarce = taiga::bus::get(game, sim, taiga::bus::kOutlook) == Fixed::fromInt(1);
        const bool migration = taiga::bus::get(game, sim, taiga::bus::kOutlook) == Fixed::fromInt(2);
        const bool fire = taiga::bus::get(game, sim, taiga::bus::kIncident) == Fixed::fromInt(2);
        const V2 fireAt{taiga::bus::get(game, sim, taiga::bus::kFireX), taiga::bus::get(game, sim, taiga::bus::kFireZ)};
        const Fixed fireR = taiga::bus::get(game, sim, taiga::bus::kFireR);

        // ---- pool: place, re-place, cool down, scarce years
        for (int id = 1; id <= kHares + kDeer; ++id) {
            const Entity e = taiga::entityAt(st, key("e", id));
            const bool alive = taiga::unitAlive(sim, e);
            const bool hidden = (scarce && scarceHidden(id)) || Fixed::fromRaw(v[key("cool", id)]) > now || v["hunt"] == id;
            if (v["hunt"] == id) continue;
            if (hidden) { if (alive) taiga::removeUnit(sim, e); if (alive) v[key("e", id)] = int64_t(kNullEntity.packed()); continue; }
            if (alive) {
                const auto& t = sim.world().get<Transform>(e);
                if (taiga::steer::dist({t.pos.x, t.pos.z}, bear.p) <= fx(43)) continue;
                taiga::removeUnit(sim, e);
                v[key("e", id)] = int64_t(kNullEntity.packed());
            }
            if (Fixed::fromRaw(v[key("retry", id)]) > now) continue;
            V2 at{};
            if (!place(ground, bear.p, uint32_t(v["seed"]), id, uint32_t(v[key("draw", id)]++), at)) {
                v[key("retry", id)] = (now + fx(2) + fx(17, 100) * id).raw;
                continue;
            }
            const Entity u = game.spawn(sim, uint16_t(v[isDeer(id) ? "deerType" : "hareType"]), 0, Vec3{at.x, ground.height(at), at.y});
            v[key("e", id)] = int64_t(u.packed());
            v[key("yaw", id)] = taiga::steer::unit(taiga::steer::hash(uint32_t(v["seed"]), uint64_t(id), uint64_t(v[key("draw", id)]))).raw;
            v[key("phase", id)] = 0; v[key("speed", id)] = 0;
            if (!isDeer(id)) {
                auto hares = loadState<mech::EcologyAnimalState>(st, "hares");
                hares.animals.erase(id);
                mech::ecologyAddAnimal(hareDefs(rate), hares, id, kHareSpecies, 0, at);
                storeState(st, "hares", hares);
            } else {
                auto herd = loadState<mech::HerdState>(st, "herd");
                auto& h = herd.herds[kHerd];
                bool anyAlive = false;
                for (int d = kHares + 1; d <= kHares + kDeer; ++d) anyAlive |= d != id && taiga::unitAlive(sim, taiga::entityAt(st, key("e", d)));
                if (!anyAlive) { h.home = {at.x, {}, at.y}; h.goal = h.home; }
                if (!std::binary_search(h.members.begin(), h.members.end(), int64_t(id))) {
                    h.members.insert(std::upper_bound(h.members.begin(), h.members.end(), int64_t(id)), id);
                }
                storeState(st, "herd", herd);
            }
        }

        // ---- hares: survival-ecology decides, Steer.h walks
        {
            auto hares = loadState<mech::EcologyAnimalState>(st, "hares");
            const auto defs = hareDefs(rate);
            mech::EcologyAnimalInput in;
            for (auto it = hares.animals.begin(); it != hares.animals.end();) {
                const int id = int(it->first);
                const Entity e = taiga::entityAt(st, key("e", id));
                if (!taiga::unitAlive(sim, e) && v["hunt"] != id) { it = hares.animals.erase(it); continue; }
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
                    if (v["hunt"] == id) continue;
                    const Entity e = taiga::entityAt(st, key("e", int(id)));
                    if (!taiga::unitAlive(sim, e)) continue;
                    Mover b = body(sim, e, st, int(id));
                    const bool flee = a.behavior == mech::EcologyBehavior::Flee;
                    const Fixed pace = flee ? fx(241, 100) : (a.position == b.p ? Fixed{} : fx(46, 100));
                    taiga::steer::move(ground, b, a.goal, pace, dt, fx(3, 10), fx(4));
                    if (b.swim || !ground.inside(b.p, fx(2))) { b.p = sim.world().get<Transform>(e).pos.xz(); b.yaw = taiga::steer::wrap(b.yaw + fx(22, 100)); a.goal = b.p; }
                    a.position = b.p;
                    store(sim, e, st, int(id), b);
                }
                storeState(st, "hares", hares);
            }
        }

        // ---- deer: herds-taming decides, Steer.h walks; migration moves the herd's home
        {
            auto herd = loadState<mech::HerdState>(st, "herd");
            std::vector<mech::MemberFact> facts;
            auto& h = herd.herds[kHerd];
            std::vector<int64_t> members;
            for (int id = kHares + 1; id <= kHares + kDeer; ++id) {
                const Entity e = taiga::entityAt(st, key("e", id));
                if (!taiga::unitAlive(sim, e) || v["hunt"] == id) continue;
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
                    const Entity e = taiga::entityAt(st, key("e", id));
                    Mover b = body(sim, e, st, id);
                    const V2 dir{s.direction.x, s.direction.z};
                    const Fixed pace = s.fleeing ? fx(413, 100) * (migration ? fx(112, 100) : fx(1)) : s.speed * fx(274, 100);
                    if (pace > Fixed{} && dir.lengthSq() > Fixed{}) taiga::steer::move(ground, b, b.p + dir * fx(3), pace, dt, Fixed{}, fx(4));
                    else taiga::steer::move(ground, b, b.p, Fixed{}, dt);
                    if (b.swim || !ground.inside(b.p, fx(2))) { b.p = sim.world().get<Transform>(e).pos.xz(); b.yaw = taiga::steer::wrap(b.yaw + fx(22, 100)); }
                    store(sim, e, st, id, b);
                }
                storeState(st, "herd", herd);
            }
        }

        hunt(game, sim, st, ground, bear, now, dt, started, scarce);
    }

private:
    // wildlife.js place(): 45 tries on a ring of 11..30 m around the bear, dry, off the bank, clear of trunks.
    static bool place(const taiga::MapGround& ground, V2 bear, uint32_t seed, int id, uint32_t draw, V2& out) {
        std::vector<taiga::steer::Circle> near;
        for (int n = 0; n < 45; ++n) {
            const auto h1 = taiga::steer::hash(seed, uint64_t(id) * 977 + draw, uint64_t(n) * 2);
            const auto h2 = taiga::steer::hash(seed, uint64_t(id) * 977 + draw, uint64_t(n) * 2 + 1);
            const Fixed angle = taiga::steer::unit(h1), r = fx(11) + taiga::steer::unit(h2) * 19;
            const V2 q = bear + taiga::steer::forward(angle) * r;
            if (!ground.inside(q, fx(3)) || ground.wet(q)) continue;
            near.clear(); ground.near(q, near);
            bool clear = true;
            for (const auto& o : near) if (taiga::steer::clearance(o, q) < fx(71, 100)) { clear = false; break; }
            if (!clear) continue;
            out = q;
            return true;
        }
        return false;
    }
    static Mover body(Simulation& sim, Entity e, const NativeState& st, int id) {
        Mover b;
        const auto& t = sim.world().get<Transform>(e);
        b.p = {t.pos.x, t.pos.z}; b.y = t.pos.y; b.yaw = t.yaw;
        b.phase = Fixed::fromRaw(st.values.count(key("phase", id)) ? st.values.at(key("phase", id)) : 0);
        b.size = isDeer(id) ? fx(15, 10) : fx(6, 10);
        return b;
    }
    static void store(Simulation& sim, Entity e, NativeState& st, int id, const Mover& b) {
        st.values[key("phase", id)] = b.phase.raw;
        taiga::placeUnit(sim, e, b);
    }

    // wildlife.js catchAt() + advanceHunt(): grab inside the front cone, feed at 0.48 s, the catch fades at the finish.
    static void hunt(GameCore& game, Simulation& sim, NativeState& st, const taiga::MapGround& ground, const Bear& bear,
                     Fixed now, Fixed dt, bool started, bool scarce) {
        auto& v = st.values;
        if (v["hunt"]) {
            const int id = int(v["hunt"]);
            const Fixed t = Fixed::fromRaw(v["huntT"]) + dt;
            v["huntT"] = t.raw;
            const bool deer = isDeer(id);
            const Fixed finish = deer ? fx(216, 100) : fx(181, 100);
            const Entity e = taiga::entityAt(st, key("e", id));
            if (!v["huntFed"] && t >= fx(48, 100)) {
                v["huntFed"] = 1;
                const Fixed yield = taiga::bus::get(game, sim, taiga::bus::kYield);
                const Fixed amount = (deer ? fx(46) : fx(29)) * (yield > Fixed{} ? yield : fx(1)) * (scarce ? fx(72, 100) : fx(1));
                taiga::bus::add(game, sim, taiga::bus::kFoodAdd, amount);
                taiga::bus::add(game, sim, taiga::bus::kGame, fx(1));
                sim.emit({kEvNative, 1, bear.e, e, deer ? 2 : 1, Vec3{bear.p.x, bear.y, bear.p.y}});   // value: 1 hare, 2 deer caught
            }
            if (taiga::unitAlive(sim, e) && t < fx(0)) {
                // Wind-up: the prey is pulled to the point in front of the paw (huntPose grab curve).
                Mover b = body(sim, e, st, id);
                const V2 paw = bear.p + taiga::steer::forward(bear.yaw) * (deer ? fx(126, 100) : fx(111, 100));
                b.p = b.p + (paw - b.p) * taiga::steer::blend(fx(12), dt);
                b.y = ground.height(b.p);
                store(sim, e, st, id, b);
            }
            if (t >= finish) {
                taiga::removeUnit(sim, e);
                v[key("e", id)] = int64_t(kNullEntity.packed());
                v[key("cool", id)] = (now + fx(31)).raw;
                v["hunt"] = 0;
                game.setVar(sim, taiga::bus::kHunting, Fixed{});
            }
            return;
        }
        if (!started || taiga::bus::flag(game, sim, taiga::bus::kSleeping) || taiga::bus::flag(game, sim, taiga::bus::kLost)) return;
        const Fixed food = taiga::bus::get(game, sim, taiga::bus::kFood);
        const Fixed caught = taiga::bus::get(game, sim, taiga::bus::kGame);
        if (!taiga::bus::flag(game, sim, taiga::bus::kSharing) && food > fx(85) && caught > Fixed{}) return;
        const Fixed skill = fx(1) + fx(6, 100) * taiga::bus::get(game, sim, taiga::bus::kSkillHunting);
        const V2 f = taiga::steer::forward(bear.yaw), r = taiga::steer::right(bear.yaw);
        int best = 0; Fixed bestFront = fx(1000);
        for (int id = 1; id <= kHares + kDeer; ++id) {
            const Entity e = taiga::entityAt(st, key("e", id));
            if (!taiga::unitAlive(sim, e)) continue;
            const auto& t = sim.world().get<Transform>(e);
            const V2 d = V2{t.pos.x, t.pos.z} - bear.p;
            const Fixed front = d.dot(f), side = aiverse::fxAbs(d.dot(r));
            if (front < fx(19, 100) || front > fx(155, 100) || side > fx(58, 100) * skill) continue;
            if (aiverse::fxAbs(t.pos.y - bear.y) > fx(101, 100)) continue;
            if (!taiga::steer::lineClear(ground, bear.p, bear.p + d * fx(7, 10), fx(3, 100), 3)) continue;
            if (front < bestFront) { bestFront = front; best = id; }
        }
        if (!best) return;
        v["hunt"] = best;
        v["huntT"] = (-fx(52, 100)).raw;   // wind-up before contact
        v["huntFed"] = 0;
        game.setVar(sim, taiga::bus::kHunting, fx(1));
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaWildlife() { return std::make_unique<Wildlife>(); }
