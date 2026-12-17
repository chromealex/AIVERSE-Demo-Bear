// taiga_family (stage 3): the bear's life and lineage, its family, wolves and the fights with them.
// Ported from docs/dynasty.js (campaign: mother, partner, cubs, lessons, rival, succession), docs/events.js (nature():
// yearly outlook and incidents, the wolf pack, wolf attacks, swat and roar) and docs/family.js (what is drawn).
//
// Engine features used: MobBehaviour.h (boss-encounters) steers the wolves' approach with pack spacing; Melee.h
// times the wolves' wind-up -> leap and the bear's swat (a queued swat waits as the original's 2.2 s guard and
// starts only when a wolf is in reach); everything else is game code over GameCore units moved kinematically.
// Player input arrives as hero abilities of the bear (InputFlow -> direct-control ability buttons and keys):
//   act  (context: pair / mark a tree / roar / teach the cubs to climb), swat, call (family follows or stays)
// and the rules command "heir" (choose the successor once the cubs are grown).
#include "Life.h"
#include "Components.h"
#include "../construction/Components.h"
#include "../journeys/Components.h"
#include "../wildlife/Survival.h"
#include "../wildlife/TaigaGround.h"
#include "../core/TaigaWorld.h"
#include "../core/Components.h"
#include "engine/game/GameState.h"
#include "engine/game/Script.h"
#include "engine/game/Native.h"
#include <algorithm>
#include "engine/sim/CommonComponents.h"
#include <memory>
#include <span>
#include <stdexcept>

namespace {
using namespace aiverse;
using namespace aiverse::game;
namespace mech = aiverse::lib::mechanics;
namespace st = taiga::steer;
using taiga::family::Actor;
using taiga::family::Life;
using st::fx;
using st::V2;
using Mover = st::Body;

enum Ability { kAct, kSwat, kCall, kAbilityCount };
const char* const kAbilityIds[] = {"act", "swat", "call"};
enum Gesture : int64_t { gNone = 0, gMark, gRoar, gPair, gSwat };

// The bear, as the original's `p`.
struct Hero { Entity e = kNullEntity; Mover b; bool swim = false; };

// Everything one tick needs, so the helpers below stay small.
struct Ctx {
    GameCore& game; Simulation& sim; NativeState& state; Life& l; const taiga::MapGround& ground;
    Hero& p; Fixed dt, now;
    bool started, sleeping, lost;
    int rate;
    taiga::family::LineageComponent* r = nullptr;   // the bear's lineage component (start, tree scan)
    int workers[3] = {0, 0, 0};                     // village helper slots claimed this tick
    uint64_t crew[3] = {0, 0, 0};                   // and the member entity in each
    taiga::stage3::Dynasty* dyn = nullptr;          // public state on the bear (Components.h)
    taiga::stage3::Nature* nat = nullptr;           // public nature resource
};
// Stage 1's bear: hold flags (BearHold, other modules' fields) and the controller's climb (BearMotion).
bool hunting(Ctx& c) { const auto* h = c.sim.world().tryGetConst<taiga::BearHold>(c.p.e); return h && h->hunting; }
const taiga::bear::Pose* pose(Ctx& c) { const auto* m = c.sim.world().tryGetConst<taiga::BearMotion>(c.p.e); return m ? &m->ctl.p : nullptr; }
int climbKind(Ctx& c) { const auto* p = pose(c); return p ? taiga::climbKind(*p) : 0; }

// dynasty.js say(text, log): a 4.4 s notice; logged ones also go to the journal chronicle (newest first, 16 kept).
void say(Ctx& c, const std::string& text, bool log = false, float seconds = 4.4f) {
    c.game.postMessage(c.sim, 1, text, {}, seconds);
    if (log) { c.l.logs.insert(c.l.logs.begin(), text); if (c.l.logs.size() > 16) c.l.logs.resize(16); }
}
std::string wintersText(int64_t n) {   // dynasty.js wintersText
    const char* unit = n % 100 >= 11 && n % 100 <= 14 ? "зим" : n % 10 == 1 ? "зима" : n % 10 >= 2 && n % 10 <= 4 ? "зимы" : "зим";
    return std::to_string(n) + " " + unit;
}
bool adult(const Life& l) { return l.age >= 2; }
bool wild(const Life& l) { return l.born && !l.grown; }
Fixed dist(const Actor& a, V2 b) { return st::dist(a.b.p, b); }

int typeOf(Ctx& c, int64_t role) {
    const char* k = role == taiga::family::kCub ? "cubType" : role == taiga::family::kWolf || role == taiga::family::kPackWolf ? "wolfType" : "adultType";
    return int(c.state.values.at(k));
}
// Spawn the actor's unit on first use, remove it when the actor leaves; place it every tick.
void sync(Ctx& c, Actor& a) {
    Entity e = a.entity ? Entity::fromPacked(a.entity) : kNullEntity;
    if (!a.active) {
        if (e != kNullEntity) taiga::removeUnit(c.sim, e);
        a.entity = 0;
        return;
    }
    if (!taiga::unitAlive(c.sim, e)) {
        e = c.game.spawn(c.sim, uint16_t(typeOf(c, a.role)), 0, Vec3{a.b.p.x, a.b.y, a.b.p.y});
        a.entity = e.packed();
    }
    Mover shown = a.b;
    if (a.onBark) shown.y += fx(108, 100) * st::smooth(Fixed{}, fx(13, 10), a.treeT) * (fx(1) - st::smooth(fx(17, 10), fx(3), a.treeT));
    taiga::placeUnit(c.sim, e, shown);
}
void start(Ctx& c, Actor& a, int64_t role, V2 at, Fixed size) {
    const uint64_t keep = a.entity;
    a = Actor{};
    a.entity = keep;
    a.role = role; a.active = true; a.b.p = at; a.b.size = size; a.b.y = c.ground.height(at);
    a.b.yaw = st::towards(at, c.p.b.p);
}
// Stage 4's camp (construction/Components.h, journeys/Components.h): read with defaults when stage 4 is absent.
// The camp: the entity carrying Village (exists once founded), its centre = that entity's Transform (map metres).
bool village(Ctx& c, V2* at = nullptr) {
    bool found = false;
    c.sim.world().eachExistingConst<taiga::stage4::Village>([&](Entity e, const taiga::stage4::Village&) {
        if (found) return;
        if (const auto* t = c.sim.world().tryGetConst<Transform>(e)) { found = true; if (at) *at = {t->pos.x, t->pos.z}; }
    });
    return found;
}
taiga::stage4::CampEffect camp(Ctx& c) {
    const auto* e = c.sim.world().tryGetConst<taiga::stage4::CampEffect>(c.p.e);
    return e ? *e : taiga::stage4::CampEffect{};
}
int skill(Ctx& c, int id) {
    const auto* s = c.sim.world().tryGetConst<taiga::stage4::Skills>(c.p.e);
    return s ? s->level[id] : 0;
}
V2 base(Ctx& c) {
    if (V2 at; village(c, &at)) return at;
    return c.l.base;
}

// ---------------------------------------------------------------- wolves (events.js wolf / pack / stagger / repel)
const mech::AttackSet& leapDefs(int rate) {
    // One attack per pack slot: the wind-up grows by .32 s per slot so the pack never springs together.
    thread_local int cached = 0;
    thread_local mech::AttackSet defs;
    if (cached != rate) {
        defs.clear();
        for (int i = 0; i < 3; ++i) {
            mech::AttackDef d; d.id = i + 1;
            d.windup = uint32_t((104 + 32 * i) * rate / 100); d.active = uint32_t(44 * rate / 100); d.recovery = 0;
            d.cancelFrom = d.windup + d.active; d.bufferTicks = 0;
            defs[d.id] = d;
        }
        cached = rate;
    }
    return defs;
}
mech::MobBehaviourConfig wolfMob() {
    mech::MobBehaviourConfig m;
    m.aggroRange = fx(40); m.loseRange = fx(40); m.stopDistance = fx(21, 10); m.wander = false;
    m.spacingMilli = 1600; m.correctionMilli = 600; m.maxNeighbours = 3;
    return m;
}
bool safeFrom(Ctx& c, V2 goal, bool cub, const Actor* cubActor) {
    if (c.ground.wet(goal)) return true;
    if (cub && cubActor && (cubActor->b.swim || cubActor->onBark)) return true;
    return !cub && c.p.swim;
}
// Recoil after a swat: 1.12 m along the hit with a cubic ease over .48 s, blocked by trunks.
bool stagger(Ctx& c, Actor& a) {
    if (a.staggerT < Fixed{}) return false;
    const Fixed t = a.staggerT, t2 = aiverse::fxClamp(t + c.dt / fx(48, 100), Fixed{}, fx(1));
    auto cube = [](Fixed u) { const Fixed v = fx(1) - u; return v * v * v; };
    const V2 q = a.b.p + a.staggerDir * (fx(112, 100) * (cube(t) - cube(t2)));
    std::vector<st::Circle> near; c.ground.near(q, near);
    bool blocked = false;
    for (const auto& o : near) if (!o.low && st::clearance(o, q) < fx(32, 100)) blocked = true;
    if (!blocked) a.b.p = q;
    st::move(c.ground, a.b, a.b.p, Fixed{}, c.dt);
    a.staggerT = t2 >= fx(1) ? Fixed::fromInt(-1) : t2;
    return true;
}
void repel(Ctx& c, Actor& a, int64_t side) {
    a.leap = {};
    a.flee = c.now + fx(5);
    c.l.repelled++;
    if (side) {
        const Fixed ang = st::towards(c.p.b.p, a.b.p) + st::rad(330) * side;
        a.staggerT = Fixed{}; a.staggerDir = st::forward(ang); a.staggerSide = side;
    }
}
// One wolf against its goal (the bear or a cub): circle, commit to a point, wind up, leap, bite unless dodged,
// roared at or behind a trunk, then rest and circle out.
void wolf(Ctx& c, Actor& a, V2 goal, bool cub, int i, const Actor* cubActor, std::span<const mech::MobNeighbour> pack) {
    auto& l = c.l;
    if (safeFrom(c, goal, cub, cubActor) || a.flee > Fixed{} || c.sleeping || c.lost || !c.started) {
        a.leap = {}; st::move(c.ground, a.b, a.b.p, Fixed{}, c.dt); return;
    }
    const Fixed gap = st::dist(a.b.p, goal);
    a.rest = aiverse::fxMax(Fixed{}, a.rest - c.dt);
    const auto& defs = leapDefs(c.rate);
    const auto phase = mech::attackPhase(defs, a.leap, c.sim.tick());
    if (phase == mech::AttackPhase::Idle && a.rest > fx(175, 100)) {
        const Fixed f = st::towards(goal, a.b.p) + st::rad(450) * (i == 1 ? -1 : 1);
        st::move(c.ground, a.b, goal + st::forward(f) * fx(42, 10), fx(38, 10), c.dt);
        return;
    }
    int64_t request = 0;
    if (phase == mech::AttackPhase::Idle && gap < fx(345, 100) && a.rest == Fixed{}) {
        request = i + 1; a.attackAt = goal; a.attackCub = cub;
    }
    mech::stepMelee(defs, a.leap, c.sim.tick(), request, [](int64_t) { return true; });
    const auto now = mech::attackPhase(defs, a.leap, c.sim.tick());
    if (now == mech::AttackPhase::Idle) {
        // MobBehaviour: hunt the goal with pack spacing; circle in on an arc while farther than 4 m.
        mech::MobSelf self; self.id = 10 + i; self.position = a.b.p; self.home = a.b.p; self.anchor = a.b.p; self.radius = fx(4, 10);
        mech::MobCandidate target; target.id = cub ? 2 : 1; target.position = goal;
        auto d = mech::stepMob(wolfMob(), a.mob, c.sim.tick(), self, std::span<const mech::MobCandidate>(&target, 1), pack, c.sim.rng(),
                               [](V2, V2) { return true; });
        const Fixed arc = gap > fx(4) ? fx(135, 100) : Fixed{};
        const Fixed f = st::towards(goal, a.b.p) + st::rad(700) * (i == 1 ? -1 : 1);
        V2 aim = goal + st::forward(f) * arc;
        if (d && d->approach) aim = aim + d->correction * fx(2);
        st::move(c.ground, a.b, aim, gap > fx(6) ? fx(365, 100) : fx(255, 100), c.dt, fx(21, 10));
        return;
    }
    const auto& def = defs.at(a.leap.attack);
    const uint32_t age = c.sim.tick() - a.leap.started;
    if (now == mech::AttackPhase::Windup) {
        st::move(c.ground, a.b, a.b.p, Fixed{}, c.dt);
        a.b.yaw = st::wrap(st::towards(a.b.p, a.attackAt));
        const Fixed left = Fixed::fromRatio(int64_t(def.windup - age), c.rate);
        if (c.dyn->warningT == Fixed{} || c.dyn->warningT > left) {
            c.dyn->warningT = left;
            c.dyn->warningCub = a.attackCub;
        }
        return;
    }
    // Active: the leap toward the committed point; the bite resolves on the last active tick.
    st::move(c.ground, a.b, a.attackAt, fx(78, 10), c.dt, a.attackCub ? fx(68, 100) : fx(1), fx(6));
    if (age + 1 < def.windup + def.active) return;
    a.leap = {};
    a.rest = fx(295, 100) + fx(17, 100) * i;
    const Fixed range = st::dist(a.b.p, goal);
    if (a.attackCub != cub || range > (cub ? fx(122, 100) : fx(166, 100)) || st::dist(goal, a.attackAt) > fx(135, 100)) return;
    if (l.gesture == gRoar && l.gestureT > fx(26, 100)) return;
    if (!st::lineClear(c.ground, a.b.p, goal, fx(9, 100), 3)) return;
    const bool cover = camp(c).sheltered || taiga::s2::shelter(c.sim);
    const int64_t loss = cub ? (cover ? 3 : 7) : (cover ? 2 : 5);   // ceil(7 * .3) = 3, ceil(5 * .3) = 2
    if (cub) l.care = aiverse::fxMax(Fixed{}, l.care - Fixed::fromInt(loss));
    else taiga::s2::loseFood(c.sim, c.p.e, Fixed::fromInt(loss));
    c.sim.emit({kEvNative, 1, c.p.e, Entity::fromPacked(a.entity), cub ? 12 : 11, Vec3{goal.x, c.p.b.y, goal.y}});   // 11 bite bear, 12 bite cub
    say(c, cub ? "Медвежонок ранен · −" + std::to_string(loss) + " сил" : "Укус волка · −" + std::to_string(loss) + "% сытости", false, 1.25f);   // game.bite
}

// ---------------------------------------------------------------- nature (events.js)
const char* const kIncidentName[] = {"", "Наводнение", "Лесной пожар", "Волчья стая", "Ход лосося"};
// events.js incidents[].tip in full (the journal) and the outlook names / journal.js effects (TaigaBus kOutlook order)
const char* const kIncidentFullTip[] = {"", "Вода затопит низкие берега. Ищите возвышенность и обходите глубокие места.",
    "Огонь распространяется по сухой земле. Уходите к воде и держите медвежат рядом.",
    "Волки готовят бросок. Зарычите в радиусе 6 м или отойдите с пути. Навес защищает семью.",
    "Косяки идут вверх по реке. Ловите лосося у перекатов и водопадов. Улов даёт больше сытости."};
const char* const kOutlookNames[] = {"Тихий год", "Неурожайный год", "Миграция стад", "Засуха", "Ранний мороз"};
const char* const kOutlookEffects[] = {"Соберите семью и сохраните её владения.",
    "Дичи меньше, и мясо даёт на 28% меньше сытости. Ловите лосося и пользуйтесь тайниками.",
    "Олени кочуют по лесу. Звери бегут быстрее. За рыбой отправляйтесь к водопаду.",
    "Сытость убывает быстрее, а добыча даёт меньше пищи.",
    "Зимой расход сил возрастает. К спячке нужно больше еды."};
const char* const kIncidentTip[] = {"", "Вода затопит низкие берега", "Огонь распространяется по сухой земле",
                                    "Волки готовят бросок", "Косяки идут вверх по реке"};
const char* const kIncidentEnd[] = {"", "Вода вернулась в русло", "Пожар погас", "Волки отступили", "Косяки лосося ушли вверх по реке"};
// choices per season slot (events.js uses cal.index: 0 autumn, 1 winter, 2 spring, 3 summer)
const std::vector<int64_t> kChoices[] = {{4, 1, 2, 3}, {3}, {1, 4, 3}, {2, 3, 4, 1}};

Fixed roll(Ctx& c) { auto& n = c.l.nature; return st::unit(st::hash(n.seed, n.draw++, 932)); }
void endIncident(Ctx& c, bool message) {
    auto& n = c.l.nature;
    if (c.l.alert == 3) c.l.alert = 0;
    if (message && n.kind) say(c, kIncidentEnd[n.kind], true);
    n.kind = 0; n.wait = fx(65) + roll(c) * 49;
    for (auto& w : c.l.pack) w.active = false;
}
void newYear(Ctx& c) {
    auto& n = c.l.nature;
    n.year = c.l.winters;
    if (!n.year) { n.outlook = 0; return; }
    if (n.years.empty()) n.years = {1, 2, 3, 4};   // draw without replacement
    const size_t k = size_t((roll(c) * int64_t(n.years.size())).raw >> 16);
    n.outlook = n.years[std::min(k, n.years.size() - 1)];
    n.years.erase(n.years.begin() + std::ptrdiff_t(std::min(k, n.years.size() - 1)));
}
void beginIncident(Ctx& c) {
    auto& n = c.l.nature; auto& l = c.l;
    const int slot = taiga::s2::season(c.sim) & 3;
    const bool dry = !c.ground.wet(c.p.b.p);
    std::vector<int64_t> eligible;
    for (const int64_t k : kChoices[slot]) {
        if (k == 3 && !(l.paired && dry && !c.p.swim && n.last != 3)) continue;
        if (k == 2 && !(dry && l.age >= 2)) continue;
        eligible.push_back(k);
    }
    if (eligible.empty()) { n.wait = fx(9); return; }
    std::vector<int64_t> available;
    for (auto k : eligible) if (std::find(n.bag.begin(), n.bag.end(), k) == n.bag.end()) available.push_back(k);
    if (available.empty()) {
        n.bag.clear();
        for (auto k : eligible) if (k != n.last) available.push_back(k);
        if (available.empty()) available = eligible;
    }
    const int64_t kind = available[std::min(size_t((roll(c) * int64_t(available.size())).raw >> 16), available.size() - 1)];
    const Fixed duration = aiverse::fxMin(kind == 3 ? fx(48) : fx(1000), fx(76) + roll(c) * 29);
    if (kind == 2) {
        const V2 q = st::clearing(c.ground, c.p.b.p, c.p.b.yaw + (roll(c) - fx(1, 2)) * fx(24, 100), fx(10));
        if (st::dist(q, c.p.b.p) < fx(7)) { n.wait = fx(7); return; }
        n.fire = q;
    }
    if (kind == 3) {
        const Fixed angle = c.p.b.yaw + roll(c) / 2;
        V2 at[3];
        for (int i = 0; i < 3; ++i) {
            at[i] = st::clearing(c.ground, c.p.b.p, angle + Fixed::fromRatio(i, 3), fx(12) + fx(2) * i);
            if (st::dist(at[i], c.p.b.p) < fx(9)) { n.wait = fx(8); return; }
            for (int j = 0; j < i; ++j) if (st::dist(at[i], at[j]) < fx(3)) { n.wait = fx(8); return; }
        }
        for (int i = 0; i < 3; ++i) start(c, l.pack[i], taiga::family::kPackWolf, at[i], fx(74, 100));
        l.alert = 3;
    }
    n.bag.push_back(kind); n.last = kind; n.kind = kind; n.elapsed = Fixed{}; n.duration = duration; n.season = slot;
    say(c, std::string(kIncidentName[kind]) + ". " + kIncidentTip[kind], true);
}
void pack(Ctx& c) {
    auto& l = c.l; auto& n = l.nature;
    std::vector<mech::MobNeighbour> mates;
    for (int i = 0; i < 3; ++i) if (l.pack[i].active) mates.push_back({10 + i, l.pack[i].b.p, fx(4, 10)});
    bool any = false;
    for (int i = 0; i < 3; ++i) {
        Actor& a = l.pack[i];
        if (!a.active) continue;
        any = true;
        if (a.flee > Fixed{}) {
            if (stagger(c, a)) continue;
            const Fixed ang = st::towards(c.p.b.p, a.b.p);
            st::move(c.ground, a.b, a.b.p + st::forward(ang) * fx(8), fx(445, 100), c.dt);
            if (st::dist(a.b.p, c.p.b.p) > fx(24) || c.now > a.flee) a.active = false;
            continue;
        }
        Actor* cub = wild(l) && i > 0 && l.cub[i - 1].active && dist(l.cub[i - 1], c.p.b.p) < fx(12) ? &l.cub[i - 1] : nullptr;
        if (st::dist(a.b.p, c.p.b.p) > fx(28) && (!cub || dist(*cub, a.b.p) > fx(24))) { a.flee = c.now + fx(1, 10); a.leap = {}; continue; }
        wolf(c, a, cub ? cub->b.p : c.p.b.p, cub != nullptr, i, cub, mates);
    }
    if (!any && n.kind == 3) endIncident(c, false), say(c, "Стая ушла. Семья в безопасности");
}
void nature(Ctx& c) {
    auto& l = c.l; auto& n = l.nature;
    c.dyn->warningT = Fixed{};
    if (n.year != l.winters) { newYear(c); if (n.kind) endIncident(c, false); n.wait = fx(32) + roll(c) * 20; }
    if (n.wait < Fixed{}) n.wait = fx(32) + roll(c) * 20;
    const int slot = taiga::s2::season(c.sim) & 3;
    if (n.kind && n.season != slot) endIncident(c, false);
    const bool playing = c.started && !c.sleeping && !c.lost;
    if (!n.kind && playing) {
        n.wait = aiverse::fxMax(Fixed{}, n.wait - c.dt);
        if (n.wait == Fixed{} && !l.alert && !l.gesture && !hunting(c)) beginIncident(c);
    }
    if (n.kind == 3 && l.alert != 3) endIncident(c, false);
    else if (n.kind && playing) {
        n.elapsed += c.dt;
        if (n.elapsed >= n.duration) endIncident(c, true);
        else if (n.kind == 3) pack(c);
    }
    c.nat->outlook = int32_t(n.outlook);
    c.nat->incident = int32_t(n.kind);
    c.nat->elapsed = n.kind ? n.elapsed : Fixed{};
    c.nat->left = n.kind ? n.duration - n.elapsed : Fixed{};
    Fixed radius{};
    if (n.kind == 2) {
        radius = (fx(115, 100) + fx(88, 10) * st::smooth(Fixed{}, fx(48), n.elapsed)) * st::smooth(Fixed{}, fx(15), n.duration - n.elapsed);
        if (playing && st::dist(c.p.b.p, n.fire) < radius && !c.p.swim) taiga::s2::loseFood(c.sim, c.p.e, fx(165, 100) * c.dt);
        if (playing && wild(l))
            for (auto& cub : l.cub) if (cub.active && dist(cub, n.fire) < radius && !cub.b.swim) { l.care = aiverse::fxMax(Fixed{}, l.care - fx(64, 100) * c.dt); break; }
    }
    c.nat->fireX = n.fire.x;
    c.nat->fireZ = n.fire.y;
    c.nat->fireR = radius;
}

// ---------------------------------------------------------------- family and lineage (dynasty.js)
void danger(Ctx& c, int64_t kind) {
    auto& l = c.l;
    l.alert = kind; l.pressure = Fixed{}; l.visitor.active = false;
    const bool w = kind == 1;
    const V2 from = w ? c.p.b.p : (l.marks.empty() ? c.p.b.p : l.marks.back().p);
    start(c, l.visitor, w ? taiga::family::kWolf : taiga::family::kRival, st::clearing(c.ground, from, c.p.b.yaw + fx(16, 100), w ? fx(9) : fx(4)), w ? fx(73, 100) : fx(113, 100));
    say(c, w ? "Волк идёт по следу. Подойдите и зарычите" : "Медведь у метки. Отгоните соперника");
}
bool together(Ctx& c) {
    for (auto& a : c.l.cub) if (!a.active || a.role != taiga::family::kCub || dist(a, c.p.b.p) >= fx(8)) return false;
    return true;
}
void roam(Ctx& c, Actor& a, int slot) {
    const int64_t cycle = int64_t(c.now.raw >> 16) / 9 + slot;
    if (a.cycle != cycle) { a.cycle = cycle; a.patch = st::clearing(c.ground, base(c), Fixed::fromRatio(cycle * 2400 + slot * 1000, 6283), fx(2) + fx(85, 100) * slot); }
    st::move(c.ground, a.b, c.started && !c.sleeping ? a.patch : a.b.p, dist(a, base(c)) > fx(10) ? fx(38, 10) : fx(115, 100), c.dt, fx(4, 10));
}
void milestone(Ctx& c) {
    auto& l = c.l;
    l.following = false; l.winters++; l.age = adult(l) ? l.age + 1 : 1; l.contested = false;
    say(c, std::string(l.winters % 10 == 0 ? "Юбилейная весна" : "Новая весна") + " · позади " + wintersText(l.winters), true);
    if (l.paired && !l.born) {
        l.born = l.winters; l.care = fx(90);
        say(c, std::string("В берлоге родились ") + taiga::family::kNames[l.cubs[0]] + " и " + taiga::family::kNames[l.cubs[1]], true);
    }
}
void prepare(Ctx& c) {
    auto& l = c.l;
    const int64_t role = !adult(l) ? taiga::family::kMother : wild(l) ? taiga::family::kCub : taiga::family::kNone;
    if (role == taiga::family::kMother && !l.mother.active)
        start(c, l.mother, role, st::clearing(c.ground, base(c), c.p.b.yaw - fx(73, 1000), fx(31, 10)), fx(104, 100));
    if (role == taiga::family::kCub && !l.cub[0].active)
        for (int i = 0; i < 2; ++i) start(c, l.cub[i], role, st::clearing(c.ground, base(c), c.p.b.yaw + fx(334, 1000) + Fixed::fromRatio(i * 2000, 6283), fx(17, 10)), fx(43, 100));
    // Partner: after leaving the start, the scent of another bear leads to a glade 52..61 m away (findGlade).
    if (adult(l) && !l.partner.active) {
        if (l.paired) start(c, l.partner, taiga::family::kPartner, st::clearing(c.ground, base(c), c.p.b.yaw + fx(1, 2), fx(3)), fx(1));
        else {
            if (!l.searching) { l.searching = true; l.origin = c.p.b.p; }
            if (!l.glade && st::dist(c.p.b.p, l.origin) >= fx(14) && !l.alert && !c.sleeping && l.retry <= c.now) {
                for (int i = 0; i < 48 && !l.glade; ++i) {
                    const Fixed yaw = c.p.b.yaw + Fixed::fromRatio((i % 2 ? 1 : -1) * (180 + 210 * i), 6283);
                    const Fixed r = fx(52) + fx(9) * st::unit(st::hash(l.generation, uint64_t(i), 51));
                    const V2 q = c.p.b.p + st::forward(yaw) * r;
                    if (!c.ground.inside(q, fx(6)) || c.ground.wet(q)) continue;
                    const V2 g = st::clearing(c.ground, q, yaw, fx(24, 10));
                    if (st::dist(g, q) > Fixed{}) { l.glade = true; l.gladeAt = g; }
                }
                if (l.glade) say(c, "Ветер принёс запах другого медведя. Идите по следу", true);
                else l.retry = c.now + fx(5);
            }
            if (l.glade) start(c, l.partner, taiga::family::kMate, l.gladeAt, fx(1));
        }
    }
}
// village.js step() for one helper. Stage 4 plans the work on the member's CampTask (construction/Components.h):
// this module writes slot / role / at, taiga_construction the task and its target. Walk to the target at 2.55 m/s
// (2.05 carrying), stop at the task's distance, then turn to the work point. False: not on duty now.
bool work(Ctx& c, Actor& a, int slot, int role) {
    auto& l = c.l;
    const Entity e = Entity::fromPacked(a.entity);
    if (!a.active || e == kNullEntity || !c.sim.world().alive(e)) return false;
    auto* ct = c.sim.world().tryGet<taiga::stage4::CampTask>(e);
    if (!ct) ct = &c.sim.world().add<taiga::stage4::CampTask>(e);
    c.workers[slot] = role;
    c.crew[slot] = e.packed();
    ct->slot = slot; ct->role = role;
    const bool duty = !c.sleeping && !c.lost && !l.alert && !l.following && a.treeT < Fixed{} &&
                      !(role == 4 && l.age >= 2) && !(role == 3) && !(role == 1 && !l.paired);
    const int64_t task = ct->task;
    if (!duty) { ct->at = -1; return false; }
    if (!task) { ct->at = 0; return false; }
    const V2 goal{ct->x, ct->z};
    const Fixed stop = task == 7 ? fx(16, 100) : task == 8 || task == 9 ? fx(78, 100) * a.b.size : task == 4 ? fx(103, 100) : fx(34, 100);
    const Fixed gap = st::dist(a.b.p, goal);
    st::move(c.ground, a.b, goal, task == 4 ? fx(205, 100) : fx(255, 100), c.dt, stop);
    const bool at = gap < stop + fx(23, 100);
    if (at && (task == 7 || task == 9) && ct->face) {
        const V2 face{ct->faceX, ct->faceZ};
        a.b.yaw = st::wrap(a.b.yaw + st::turn(a.b.yaw, st::towards(a.b.p, face)) * aiverse::fxMin(fx(1), c.dt * 7));
    }
    a.task = at ? task : 0;
    ct->at = at ? 1 : 0;
    return true;
}

void companions(Ctx& c) {
    auto& l = c.l; auto& p = c.p.b;
    for (int slot = 0; slot < 3; ++slot) c.workers[slot] = 0, c.crew[slot] = 0;
    auto follow = [&](Actor& a, Fixed forward, Fixed offset, Fixed pace) {
        const V2 goal = p.p + st::forward(p.yaw) * forward - st::right(p.yaw) * offset;   // world.js side axis (sin yaw, cos yaw) = -right
        st::move(c.ground, a.b, c.started ? goal : a.b.p, pace, c.dt);
    };
    if (l.mother.active) {
        if (adult(l) && c.now > l.retire) l.mother.active = false;
        else if (adult(l)) follow(l.mother, fx(14), fx(-8), fx(3));
        else if (!l.following) { if (!work(c, l.mother, 1, 4)) roam(c, l.mother, 0); }
        else follow(l.mother, fx(188, 100), fx(16, 10), dist(l.mother, p.p) > fx(5) ? fx(66, 10) : fx(4));
    }
    for (int i = 0; i < 2; ++i) {
        Actor& a = l.cub[i];
        if (!a.active) continue;
        const Fixed side = i ? fx(1) : fx(-1);
        a.b.size = st::damp(a.b.size, l.grown ? fx(88, 100) : aiverse::fxMin(fx(75, 100), fx(42, 100) + fx(61, 1000) * l.feeds + fx(14, 100) * (l.winters - l.born)), fx(16, 10), c.dt);
        if (l.grown) {
            if (c.now > l.retire) { a.active = false; continue; }
            follow(a, fx(14), side * 8, fx(3));
            continue;
        }
        if (!l.following) { a.treeT = Fixed::fromInt(-1); a.onBark = false; if (!work(c, a, i + 1, 2)) roam(c, a, i); continue; }
        if (a.treeT >= Fixed{} && st::dist(a.tree, p.p) > fx(9)) a.treeT = Fixed::fromInt(-1);
        if (a.treeT >= Fixed{}) {
            // dynasty.js companions(): the cub walks to its side of the bear's trunk, then up and down over 3 s.
            const V2 spot = a.tree + st::forward(p.yaw + side * st::rad(1500)) * (a.treeR + fx(24, 100));
            if (a.treeT > Fixed{} || st::dist(a.b.p, spot) < fx(55, 100)) a.treeT += c.dt;
            st::move(c.ground, a.b, c.started ? spot : a.b.p, dist(a, p.p) > fx(5) ? fx(66, 10) : fx(4), c.dt);
            a.onBark = a.treeT > Fixed{};
            if (a.treeT > fx(3)) {
                a.treeT = Fixed::fromInt(-1); a.onBark = false;
                if (!l.climbed) { l.climbed = true; say(c, "Медвежата освоили лазание", true); }
            }
            continue;
        }
        follow(a, fx(-143, 100), side * fx(104, 100), dist(a, p.p) > fx(5) ? fx(66, 10) : fx(4));
    }
    // Partner / mate.
    Actor& m = l.partner;
    if (m.active) {
        if (l.paired) {
            if (!l.following) { if (!work(c, m, 0, 1)) roam(c, m, 2); }
            else follow(m, fx(-16, 10), wild(l) ? fx(245, 100) : fx(175, 100), dist(m, p.p) > fx(5) ? fx(7) : fx(4));
        } else if (dist(m, p.p) < fx(8)) {
            if (!l.seen) { l.seen = true; say(c, "Медведь заметил вас. Подойдите на три метра", true); }
            st::move(c.ground, m.b, m.b.p, Fixed{}, c.dt);
            m.b.yaw = st::wrap(m.b.yaw + st::turn(m.b.yaw, st::towards(m.b.p, p.p)) * st::blend(fx(2), c.dt));
        } else if (dist(m, l.gladeAt) > fx(4)) st::move(c.ground, m.b, l.gladeAt, fx(63, 100), c.dt, fx(35, 100));
        else st::move(c.ground, m.b, m.b.p, Fixed{}, c.dt);
    }
    // Members off duty this tick (following the bear, grown, gone): at -1 on their CampTask, stage 4 skips them.
    c.sim.world().each<taiga::stage4::CampTask>([&](Entity e, taiga::stage4::CampTask& ct) {
        if (ct.slot < 0 || ct.slot > 2 || c.crew[ct.slot] != e.packed()) ct.at = -1;
    });
    c.dyn->paired = l.paired;
    c.dyn->following = l.following;
    // Visitor: the lone wolf after the cubs or the rival at the last mark.
    Actor& a = l.visitor;
    if (!a.active) return;
    const Fixed gap = dist(a, p.p);
    if (a.flee > Fixed{}) {
        if (stagger(c, a)) return;
        st::move(c.ground, a.b, a.b.p + st::forward(st::towards(p.p, a.b.p)) * fx(10), fx(4), c.dt);
        if (gap > fx(21) || c.now > a.flee) a.active = false;
        return;
    }
    if (a.role == taiga::family::kWolf) {
        if (!l.cub[0].active) { a.active = false; l.alert = 0; return; }
        wolf(c, a, l.cub[0].b.p, true, 0, &l.cub[0], {});
        if (gap > fx(28) && dist(a, l.cub[0].b.p) > fx(24)) { a.active = false; l.alert = 0; l.guarded = true; say(c, "Вы увели медвежат от волка", true); }
        return;
    }
    if (l.marks.empty()) { a.active = false; l.alert = 0; return; }
    const V2 goal = l.marks.back().p;
    st::move(c.ground, a.b, c.started ? goal : a.b.p, fx(155, 100), c.dt, fx(135, 100));
    if (st::dist(a.b.p, goal) < fx(25, 10) && !c.sleeping && c.started) {
        l.pressure += c.dt;
        if (l.pressure > fx(68)) { l.marks.pop_back(); l.alert = 0; a.flee = c.now + fx(5); l.pressure = Fixed{}; say(c, "Соперник стёр одну из меток", true); }
    }
}
void progress(Ctx& c) {
    auto& l = c.l;
    const int64_t year = taiga::s2::years(c.sim);
    if (l.lastYear < 0) l.lastYear = year;
    if (year != l.lastYear) { l.lastYear = year; milestone(c); }
    const int64_t fish = taiga::s2::fish(c.sim, c.p.e), game = taiga::stage3::hunter(c.sim.world(), c.p.e).game;
    if (fish + game > l.hits) {
        l.kills++;
        if (wild(l) && together(c)) {
            l.feeds++; l.care = aiverse::fxMin(fx(100), l.care + fx(38));
            if (fish > l.fish) l.fished = true;
            say(c, fish > l.fish ? "Медвежата научились ловить рыбу" : "Вы поделились добычей с медвежатами", true);
        }
        l.hits = fish + game; l.fish = fish;
    }
    if (!adult(l) && fish > 0 && game > 0) { l.following = false; l.age = 2; l.retire = c.now + fx(7); say(c, "Вы выросли. Исследуйте лес в поисках пары", true); }
    if (wild(l)) {
        bool far = false;
        for (auto& a : l.cub) far |= a.active && dist(a, c.p.b.p) > fx(12);
        if (!c.sleeping && c.started) l.care = aiverse::fxMax(Fixed{}, l.care - c.dt * (l.following && far ? fx(42, 100) : fx(13, 100)));
        if (together(c) && l.cub[0].b.swim && l.cub[1].b.swim && c.p.swim) l.swim += c.dt;
        if (l.swim > fx(13, 10) && !l.swam) { l.swam = true; say(c, "Медвежата держатся на воде", true); }
        // The bear climbs a thick trunk (not a flexing sapling) with the cubs close: they climb it after her.
        const auto* bp = pose(c);
        const bool treeClimb = bp && taiga::climbKind(*bp) == 1 && bp->climb.ob;
        const bool flex = treeClimb && bp->climb.hasFlex;
        if (l.following && treeClimb && !flex && bp->climb.rise > .85 && !l.climbed) {
            bool close = false;
            for (auto& a : l.cub) close |= a.active && dist(a, c.p.b.p) < fx(7);
            if (close) for (auto& a : l.cub)
                if (a.active && a.treeT < Fixed{}) {
                    a.tree = {taiga::real(taiga::toMapX(bp->climb.ob->x)), taiga::real(taiga::toMapZ(bp->climb.ob->z))};
                    a.treeR = taiga::real(bp->climb.ob->r); a.treeT = Fixed{};
                }
        }
        if (together(c) && !l.guarded && !l.alert && l.feeds >= 1 && !c.ground.wet(c.p.b.p)) danger(c, 1);
        if (l.care == Fixed{}) {
            l.born = 0; l.feeds = 0; l.swam = l.fished = l.climbed = l.guarded = false;
            for (auto& a : l.cub) a.active = false;
            if (l.alert == 1) { l.alert = 0; l.visitor.active = false; }
            say(c, "Вы потеряли выводок. Следующей весной можно попробовать снова", true);
        } else if (l.winters > l.born && l.feeds >= 2 && l.fished && l.swam && l.climbed && l.guarded) {
            l.grown = true; l.retire = c.now + fx(7);
            say(c, "Наследники выросли. Передать владения можно в журнале рода", true);
        }
    }
    if (!l.alert && !l.contested && l.marks.size() >= 3 && !wild(l) && !c.sleeping && !c.lost) danger(c, 2);
}

// dynasty.js scanTrees(): the nearest trunk of width >= .28 in the 3 x 3 patches (16 m) around the bear that is
// 4.5 m or more from every mark; kept in the state for act(), guide() and the view snapshot.
void scanTrees(Ctx& c) {
    auto& v = *c.r;
    v.treeHas = false;
    const auto* gs = c.sim.world().resourceConst<aiverse::game::GameState>();
    if (!gs) return;
    const taiga::ForestTypes types(c.game);
    const double px = taiga::toWorldX(c.p.b.p.x.toDouble()), pz = taiga::toWorldZ(c.p.b.p.y.toDouble());
    const int i = int(std::floor(px / 16)), j = int(std::floor(pz / 16));
    double best = 1e18, bx = 0, bz = 0;
    const aiverse::game::ColliderShape* tree = nullptr;
    // the forest entities of the 3 x 3 patches (within 2 * 16 * sqrt 2 m of the bear)
    gs->hash.query(Vec3{c.p.b.p.x, {}, c.p.b.p.y}, fx(46), [&](Entity e) {
        const auto* s = c.sim.world().tryGetConst<aiverse::game::ColliderShape>(e);
        const auto* u = c.sim.world().tryGetConst<aiverse::game::Unit>(e);
        const auto* t = c.sim.world().tryGetConst<aiverse::Transform>(e);
        if (!s || !u || !t || u->hp <= Real{} || !types.tree(u->type)) return;
        const double ax = taiga::toWorldX(t->pos.x.toDouble()), az = taiga::toWorldZ(t->pos.z.toDouble());
        const int u2 = int(std::floor(ax / 16)), w2 = int(std::floor(az / 16));
        if (u2 < i - 1 || u2 > i + 1 || w2 < j - 1 || w2 > j + 1) return;
        const double d = std::hypot(ax - px, az - pz);
        if (taiga::ForestTypes::width(*s) < fx(28, 100) || d > best) return;
        for (const auto& m : c.l.marks)
            if (std::hypot(taiga::toWorldX(m.p.x.toDouble()) - ax, taiga::toWorldZ(m.p.y.toDouble()) - az) < 4.5) return;
        if (d == best && tree && (ax > bx || (ax == bx && az > bz))) return;   // stable tie order
        best = d; tree = s; bx = ax; bz = az; v.treeE = e.packed();
        v.tree = {t->pos.x, t->pos.z};
    });
    if (!tree) return;
    v.treeHas = true;
    v.treeR = tree->radius;
}
// The scanned tree; true when it is within reach for a mark (dynasty.js guide: dist < tree.r + 2.08).
bool scanned(const taiga::family::LineageComponent* res, V2& tree, Fixed& r) {
    if (!res || !res->treeHas) return false;
    tree = res->tree; r = res->treeR;
    return true;
}
bool markable(Ctx& c, V2& tree, Fixed& r) { return scanned(c.r, tree, r) && st::dist(tree, c.p.b.p) < r + fx(208, 100); }
Actor* threat(Ctx& c) {
    auto& l = c.l;
    if (l.alert == 3) {
        Actor* best = nullptr;
        for (auto& w : l.pack) if (w.active && w.flee == Fixed{} && (!best || dist(w, c.p.b.p) < dist(*best, c.p.b.p))) best = &w;
        return best;
    }
    if ((l.alert == 1 || l.alert == 2) && l.visitor.active && l.visitor.flee == Fixed{}) return &l.visitor;
    return nullptr;
}
bool busy(Ctx& c) { return c.l.gesture || c.sleeping || c.lost || hunting(c); }

// den.js approach(world, p, target, {yaw}): a straight walk to `end` while turning to `yaw`, refused when the swept
// body (world.js shape: five circles along the spine) would touch a trunk or a rock.
bool approach(Ctx& c, V2 end, Fixed yaw) {
    static constexpr int64_t kShape[5][2] = {{993, 270}, {510, 413}, {-40, 454}, {-584, 441}, {-870, 291}};
    auto& l = c.l;
    const V2 from = c.p.b.p;
    const Fixed angle = st::turn(c.p.b.yaw, yaw), length = st::dist(from, end);
    const int steps = std::max(12, int((length / fx(16, 100)).toInt()) + 1);
    std::vector<st::Circle> near;
    for (int i = 0; i <= steps; ++i) {
        const Fixed t = Fixed::fromRatio(i, steps);
        const V2 q = from + (end - from) * t;
        const Fixed a = c.p.b.yaw + angle * t;
        near.clear(); c.ground.near(q, near);
        for (const auto& o : near) {
            if (o.low) continue;
            for (const auto& [f, r] : kShape)
                if (st::clearance(o, q + st::forward(a) * fx(f, 1000)) < fx(r, 1000) - fx(5, 1000)) return false;
        }
    }
    l.approaching = true; l.apFrom = from; l.apEnd = end; l.apYaw = c.p.b.yaw; l.apAngle = angle; l.apT = Fixed{};
    // duration max(.27, |angle| * .39, length / .93): angle in radians there, turns here
    l.apDur = aiverse::fxMax(fx(27, 100), aiverse::fxMax(aiverse::fxAbs(angle) * fx(6283, 1000) * fx(39, 100), length / fx(93, 100)));
    return true;
}

// dynasty.js guide() + act(): F roars at a threat within 6 m, greets an unpaired partner within 3.35 m, otherwise
// marks the nearest unmarked big tree within r + 2.08 m (adults); a threat out of reach leaves nothing to do.
void act(Ctx& c) {
    auto& l = c.l;
    if (busy(c) || climbKind(c)) return;
    Actor* who = l.alert ? threat(c) : (!l.paired && l.partner.active ? &l.partner : nullptr);
    const bool reachable = who && dist(*who, c.p.b.p) <= (l.alert ? fx(6) : fx(335, 100));
    V2 tree{}; Fixed r{};
    if (reachable) {
        l.gesture = l.alert ? gRoar : gPair; l.gestureLen = fx(104, 100); l.gestureAt = who->b.p;
        l.gestureYaw = st::towards(c.p.b.p, who->b.p);
    } else if (l.alert) {
        return;
    } else if (adult(l) && l.marks.size() < 12 && markable(c, tree, r)) {
        const Fixed yaw = st::towards(c.p.b.p, tree);
        if (!approach(c, tree - st::forward(yaw) * (r + fx(129, 100)), yaw)) {
            say(c, "Отступите на шаг и повернитесь к дереву");
            return;
        }
        l.gesture = gMark; l.gestureLen = fx(132, 100); l.gestureAt = tree; l.gestureYaw = yaw; l.markTree = c.r ? c.r->treeE : 0;
    } else return;
    l.gestureT = Fixed{};
}
bool inReach(Ctx& c, const Actor& w) {
    if (!w.active || w.flee > Fixed{} || w.b.swim) return false;
    if (dist(w, c.p.b.p) > fx(238, 100) * c.dyn->size || aiverse::fxAbs(w.b.y - c.p.b.y) > fx(92, 100)) return false;
    return st::lineClear(c.ground, c.p.b.p, w.b.p, fx(1, 10), 8);
}
const mech::AttackSet& swatDefs(int rate, int strength) {
    thread_local int cached = -1;
    thread_local mech::AttackSet defs;
    if (cached != rate * 16 + strength) {
        mech::AttackDef d; d.id = 1;
        d.windup = uint32_t(26 * rate / 100); d.active = std::max<uint32_t>(1, uint32_t(5 * rate / 100)); d.recovery = uint32_t(41 * rate / 100);
        d.cancelFrom = d.windup + d.active + d.recovery; d.bufferTicks = uint32_t((220 + 20 * strength) * rate / 100);   // the guard
        defs.clear(); defs[1] = d; cached = rate * 16 + strength;
    }
    return defs;
}
// The swat: a press queues it for the guard window; it starts when a wolf is in reach and lands on the active tick.
void swat(Ctx& c, bool pressed) {
    auto& l = c.l;
    const int strength = skill(c, taiga::stage4::kSkillStrength);
    const auto& defs = swatDefs(c.rate, strength);
    const bool canSwat = (l.alert == 1 || l.alert == 3) && threat(c) && !c.p.swim && !busy(c);
    auto candidates = [&](Actor*& target, int64_t& index) {
        target = nullptr; index = -2;
        if (l.alert == 1 && inReach(c, l.visitor)) { target = &l.visitor; index = -1; return; }
        if (l.alert != 3) return;
        for (int i = 0; i < 3; ++i) {
            Actor& w = l.pack[i];
            if (w.rest > fx(175, 100) && dist(w, c.p.b.p) > fx(152, 100)) continue;   // never spend it on a wolf backing out
            if (inReach(c, w) && (!target || dist(w, c.p.b.p) < dist(*target, c.p.b.p))) { target = &w; index = i; }
        }
    };
    const int64_t request = pressed && (canSwat || l.gesture == gSwat) ? 1 : 0;
    mech::stepMelee(defs, l.swat, c.sim.tick(), request, [&](int64_t) {
        if (!canSwat) return false;
        Actor* t; int64_t i; candidates(t, i);
        if (!t) return false;
        l.swatTarget = i;
        const Fixed gap = st::turn(c.p.b.yaw, st::towards(c.p.b.p, t->b.p));
        l.swatSide = aiverse::fxAbs(gap) < fx(32, 1000) ? -l.swatSide : gap < Fixed{} ? 1 : -1;
        return true;
    });
    const auto phase = mech::attackPhase(defs, l.swat, c.sim.tick());
    if (phase == mech::AttackPhase::Idle) { if (l.gesture == gSwat) l.gesture = gNone; return; }
    l.gesture = gSwat;
    Actor* target = l.swatTarget == -1 ? &l.visitor : l.swatTarget >= 0 ? &l.pack[l.swatTarget] : nullptr;
    if (target && phase == mech::AttackPhase::Windup) c.p.b.yaw = st::wrap(c.p.b.yaw + st::turn(c.p.b.yaw, st::towards(c.p.b.p, target->b.p)) * st::blend(fx(20), c.dt));
    if (phase == mech::AttackPhase::Active && c.sim.tick() - l.swat.started == defs.at(1).windup) {   // first active tick
        const bool valid = target && (l.swatTarget == -1 ? l.alert == 1 : l.alert == 3);
        if (valid && inReach(c, *target) && mech::recordMeleeHit(defs, l.swat, c.sim.tick(), l.swatTarget + 2)
            && aiverse::fxAbs(st::turn(c.p.b.yaw, st::towards(c.p.b.p, target->b.p))) < fx(137, 1000)) {
            repel(c, *target, l.swatSide);
            if (l.alert == 1) l.alert = 0;
            int left = 0;
            if (l.alert == 3) for (auto& w : l.pack) left += w.active && w.flee == Fixed{};
            if (!left && wild(l)) l.guarded = true;
            c.sim.emit({kEvNative, 1, c.p.e, Entity::fromPacked(target->entity), 21, {}});   // 21 swat hit
            say(c, "Удар лапой · волк отбит", false, .9f);   // game.fightResult
            say(c, left ? "Волк отбит · осталось " + std::to_string(left) : "Волк отбит · семья в безопасности");
        } else {
            c.sim.emit({kEvNative, 1, c.p.e, kNullEntity, 22, {}});   // 22 swat missed
            say(c, "Волк увернулся", false, .9f);
        }
    }
}
void gesture(Ctx& c) {
    auto& l = c.l;
    if (!l.gesture || l.gesture == gSwat) return;
    if (l.approaching) {
        // den.js approach: position on smooth(0, duration, elapsed), heading start + angle * t
        l.apT += c.dt;
        const Fixed t = st::smooth(Fixed{}, l.apDur, l.apT);
        c.p.b.p = l.apFrom + (l.apEnd - l.apFrom) * t;
        c.p.b.y = c.ground.height(c.p.b.p);
        c.p.b.yaw = st::wrap(l.apYaw + l.apAngle * t);
        if (l.apT >= l.apDur) l.approaching = false;
        return;
    }
    const Fixed before = l.gestureT;
    l.gestureT += c.dt;
    // p.yaw += turn(p.yaw, angle) * smooth(0, .27, t), t = elapsed / duration
    c.p.b.yaw = st::wrap(c.p.b.yaw + st::turn(c.p.b.yaw, l.gestureYaw) * st::smooth(Fixed{}, fx(27, 100), l.gestureT / l.gestureLen));
    const Fixed at = l.gestureLen * fx(3, 10);
    if (before < at && l.gestureT >= at) {
        switch (l.gesture) {
        case gMark:
            l.marks.push_back({l.gestureAt, st::towards(l.gestureAt, c.p.b.p), l.markTree});
            c.dyn->marks += 1;
            say(c, "Дерево помечено · " + std::to_string(l.marks.size()) + (l.marks.size() <= 3 ? " из 3" : " из 12"), true);
            break;
        case gRoar:
            if (l.alert == 3) {
                for (auto& w : l.pack) if (w.active && w.flee == Fixed{} && dist(w, c.p.b.p) <= fx(64, 10)) repel(c, w, 0);
                int left = 0;
                for (auto& w : l.pack) left += w.active && w.flee == Fixed{};
                if (!left) { if (wild(l)) l.guarded = true; say(c, "Вы прогнали стаю"); }
                else say(c, "Осталось волков · " + std::to_string(left));
            } else if (l.alert) {
                if (l.alert == 1) l.guarded = true; else l.contested = true;
                l.alert = 0; l.repelled++; l.visitor.leap = {}; l.visitor.flee = c.now + fx(5);
                say(c, "Опасность миновала", true);
            }
            break;
        case gPair:
            l.paired = true; l.partner.role = taiga::family::kPartner; l.base = l.partner.b.p; l.glade = false; l.searching = false;
            say(c, taiga::s2::denReady(c.sim) ? "Теперь вы вместе. Весной появятся медвежата" : "Теперь вы вместе. Подготовьте берлогу к зиме", true);
            break;
        default: break;
        }
        c.sim.emit({kEvNative, 1, c.p.e, kNullEntity, 30 + l.gesture, {}});   // 31 mark, 32 roar, 33 pair, 35 climb (sounds)
    }
    if (l.gestureT >= l.gestureLen) l.gesture = gNone;
}

// dynasty.js annualGoal(): once the cubs are grown and a den exists, one optional task a year by the outlook.
V2 denAt(Ctx& c) { V2 d{}; taiga::s2::denAt(c.sim, d.x, d.y); return d; }
bool hasHome(Ctx& c) { return taiga::s2::denReady(c.sim); }
void annualGoal(Ctx& c) {
    auto& l = c.l;
    if (!l.grown || !hasHome(c) || c.lost) return;
    const int64_t fish = taiga::s2::fish(c.sim, c.p.e), game = int64_t(taiga::stage3::hunter(c.sim.world(), c.p.e).game);
    if (l.deed.year != l.winters) l.deed = {l.winters, fish, game, false, false};
    auto& a = l.deed;
    if (a.done) return;
    const Fixed home = st::dist(c.p.b.p, denAt(c));
    bool complete = false;
    switch (l.nature.outlook) {
        case 1: complete = fish - a.fish >= 3; break;
        case 2: complete = game - a.game >= 2; break;
        case 4: complete = taiga::s2::food(c.sim, c.p.e) >= fx(85) && home <= fx(4); break;
        default:
            if (!a.far && home >= fx(150)) a.far = true;
            complete = a.far && home <= fx(4);
    }
    if (complete) {
        a.done = true; l.deeds++;
        say(c, std::string("Дело года выполнено · ") + kOutlookNames[l.nature.outlook], true);
    }
}

// dynasty.js guide() + guideElder(): the objective panel (title, task, target, detail) and the F action caption.
struct Guide { std::string title, task, detail, action; bool target = false; V2 at{}; };
Guide guide(Ctx& c) {
    auto& l = c.l; const V2 p = c.p.b.p;
    static const char* const kLabels[] = {"Уроки матери", "Свои угодья", "Встреча в лесу", "Первая весна", "Медвежата", "Хозяин тайги"};
    Guide g;
    auto target = [&](const char* title, std::string task, const V2* at, std::string detail) {
        g.title = title; g.task = std::move(task); g.detail = std::move(detail); g.target = at != nullptr; if (at) g.at = *at;
    };
    const Actor* who = l.alert ? threat(c) : (!l.paired && l.partner.active ? &l.partner : nullptr);
    const bool reachable = who && dist(*who, p) <= (l.alert ? fx(6) : fx(335, 100));
    V2 tree{}; Fixed r{};
    const bool hasTree = scanned(c.r, tree, r);
    const bool mark = adult(l) && hasTree && st::dist(tree, p) < r + fx(208, 100) && l.marks.size() < 12;
    g.action = reachable ? (l.alert ? "Зарычать" : "Создать пару") : l.alert ? "" : mark ? "Пометить дерево" : "";
    if (l.gesture) g.action.clear();
    const double wx = taiga::toWorldX(p.x.toDouble()), wz = taiga::toWorldZ(p.y.toDouble());
    const V2 river{taiga::real(taiga::toMapX(taiga::geo::riverX(taiga::geo::riverIndex(wx, wz), wz))), p.y};
    const int64_t fish = taiga::s2::fish(c.sim, c.p.e), game = int64_t(taiga::stage3::hunter(c.sim.world(), c.p.e).game);
    const int64_t sleepCost = int64_t(taiga::stage3::dynasty(c.sim.world(), c.p.e).sleepCost) - int64_t(camp(c).insulation);
    const V2 home = denAt(c);
    const V2* whoAt = who ? &who->b.p : nullptr;
    if (l.alert == 3) {
        target("Защита семьи", !who ? "Стая отступает" : reachable ? "Отбейте нападение" : "Рёв действует с 6 м", whoAt,
               "Удар лапой встречает ближайшего волка в прыжке. Рёв прогоняет всю стаю в радиусе 6 м.");
    } else if (l.alert) {
        const bool wolf = l.alert == 1;
        target(wolf ? "Защита семьи" : "Чужой след",
               reachable ? (wolf ? "Защитите малыша" : "Зарычите, чтобы прогнать") : wolf ? "Волк у медвежат" : "Защитите метку", whoAt,
               wolf ? "Волк бросается на медвежонка. Подойдите к волку и ударьте лапой вблизи или зарычите с расстояния до 6 м."
                    : "Подойдите на 6 метров и зарычите, пока соперник не стёр метку.");
    } else if (!adult(l)) {
        target(kLabels[0], !game && !fish ? "Поймайте дичь и рыбу" : game ? "Поймайте лосося" : "Догоните зайца", game ? &river : nullptr,
               "Позовите мать, если хотите идти вместе. Догоните зайца и поймайте лосося в реке. Медвежонок сам сделает бросок.");
    } else if (!l.paired) {
        const bool close = who && dist(*who, p) < fx(14);
        target(kLabels[2], reachable ? "Создайте пару" : close ? "Подойдите к медведю" : who ? "Идите по запаху" : "Исследуйте лес",
               close ? whoAt : l.glade ? &l.gladeAt : nullptr,
               who ? "След ведёт на лесную поляну. Подойдите к медведю на три метра и нажмите «Создать пару»."
                   : "Пройдите дальше в лес. Когда почуете другого медведя, стрелка укажет на поляну. Метки и берлога для знакомства не нужны.");
    } else if (!hasHome(c)) {
        target(kLabels[1], "Подготовьте берлогу", taiga::s2::den(c.sim) ? &home : nullptr,
               "Остановитесь на сухом склоне. Выкопайте нору и принесите траву для подстилки до зимы.");
    } else if (!l.born) {
        target(kLabels[3], "Перезимуйте в берлоге", &home,
               "Накопите " + std::to_string(sleepCost + 6) + "% сытости и вернитесь к берлоге осенью или зимой. Весной появятся медвежата.");
    } else if (!l.grown) {
        const bool starving = l.care < fx(32);
        const std::string task = starving ? "Срочно накормите малышей" : !l.fished ? "Покажите, как ловить рыбу" : !l.swam ? "Переплывите реку вместе"
            : l.feeds < 2 ? "Поделитесь добычей · " + std::to_string(l.feeds) + "/2" : !l.climbed ? "Залезьте на дерево шагом"
            : !l.guarded ? "Защитите медвежат" : "Проведите зиму вместе";
        const V2* at = starving ? nullptr : !l.fished || !l.swam ? &river : !l.climbed ? (hasTree ? &tree : nullptr) : l.guarded ? &home : nullptr;
        target(kLabels[4], task, at,
               "Позовите семью перед выходом из лагеря. Держите обоих малышей в пределах 8 м. Поделитесь двумя уловами, покажите рыбалку, плавание и лазание, прогоните волка и переживите вместе зиму.");
    } else {
        const auto& a = l.deed;
        const std::string hint = " Когда захотите сменить героя, выберите наследника ниже.";
        auto offer = [&](std::string task, const std::string& detail, const V2* at) {
            target("Дело года", std::move(task), at, detail + " Это дело можно пропустить." + hint);
        };
        const bool open = a.year == l.winters;
        if (!open || a.done) {
            target(kLabels[5], open ? "Дело года выполнено" : "Исследуйте тайгу", nullptr, "Продолжайте жить в тайге. Весной появится новое дело." + hint);
        } else if (l.nature.outlook == 1) {
            offer("Поймайте лосося · " + std::to_string(fish - a.fish) + "/3", "Когда дичи мало, выручает рыбалка. Поймайте трёх лососей.", &river);
        } else if (l.nature.outlook == 2) {
            offer("Добудьте дичь · " + std::to_string(game - a.game) + "/2", "Поймайте двух зверей. Ищите оленей на опушках и зайцев в подлеске.", nullptr);
        } else if (l.nature.outlook == 4) {
            const bool fed = taiga::s2::food(c.sim, c.p.e) >= fx(85);
            offer(fed ? "Вернитесь к берлоге" : "Наберите 85% сытости", "Подойдите к берлоге с сытостью не ниже 85%. Можно воспользоваться тайником.", fed ? &home : nullptr);
        } else {
            offer(a.far ? "Вернитесь к берлоге" : "Отойдите от дома на 150 м",
                  "Разведайте дальние угодья. Отойдите от берлоги на 150 метров и вернитесь к входу.", a.far ? &home : nullptr);
        }
    }
    if (c.lost) g.action.clear();
    return g;
}

class Family final : public NativeModule {
public:
    void setup(GameCore& game, Simulation& sim, NativeState& state, const Json& config) const override {
        for (const auto& [k, def] : {std::pair{"cub", "bear_cub"}, {"adult", "bear_adult"}, {"wolf", "wolf"}, {"bear", "bear"}}) {
            const std::string type = config.getStr(k, def);
            if (game.rules().findType(type) < 0) throw std::runtime_error("native module 'taiga_family': unknown type '" + type + "'");
            state.values[std::string(k) + "Type"] = game.rules().findType(type);
        }
        const auto& abilities = game.rules().types[size_t(state.values["bearType"])].abilities;
        for (int a = 0; a < kAbilityCount; ++a) {
            int64_t index = -1;
            for (size_t i = 0; i < abilities.size(); ++i) if (abilities[i].id == kAbilityIds[a]) index = int64_t(i);
            if (index < 0) throw std::runtime_error(std::string("native module 'taiga_family': the bear has no ability '") + kAbilityIds[a] + "'");
            state.values[std::string("ability_") + kAbilityIds[a]] = index;
        }
        taiga::buildGround(game.mapData(), state);
        taiga::family::registerTypes(sim);
        taiga::stage3::registerFamily(sim);
        taiga::s2::registerInboxes(sim);
        {   // CampTask is stage 4's (registered by taiga_construction); this module adds it, so make sure saves carry it
            aiverse::PersistentEcsRegistry::ComponentValue probe;
            if (!sim.persistentEcs().componentDefault("taiga.stage4.camp_task", probe))
                sim.registerPersistentComponent<taiga::stage4::CampTask>("taiga.stage4.camp_task", 1);
        }
        // the lineage starts on the bear's entity at the first tick (the bear may not exist yet)
        state.values["seed"] = config.getInt("seed", 4242);
        state.values["baseX"] = config.getInt("baseX", 400);
        state.values["baseZ"] = config.getInt("baseZ", 400);
    }

    void tick(GameCore& game, Simulation& sim, NativeState& state) const override {
        Hero p;
        p.e = taiga::findBear(game, sim);
        auto* t = p.e == kNullEntity ? nullptr : sim.world().tryGet<Transform>(p.e);
        if (!t) return;
        if (!sim.world().has<taiga::family::LineageComponent>(p.e)) {
            auto& fresh = sim.world().add<taiga::family::LineageComponent>(p.e);
            fresh.l.nature.seed = uint64_t(state.values["seed"]);
            fresh.l.base = {Fixed::fromInt(state.values["baseX"]), Fixed::fromInt(state.values["baseZ"])};
            fresh.l.care = Fixed{};
        }
        auto* res = &sim.world().get<taiga::family::LineageComponent>(p.e);
        Life l = taiga::family::gatherLife(sim, p.e);
        p.b.p = {t->pos.x, t->pos.z}; p.b.y = t->pos.y; p.b.yaw = t->yaw;
        taiga::MapGround ground(game, sim, state);
        p.swim = ground.wet(p.b.p);
        const int rate = int(sim.tickRate());
        auto& v = state.values;
        if (!res->moved && res->last != V2{} && res->last != p.b.p) res->moved = true;
        res->last = p.b.p;
        Ctx c{game, sim, state, l, ground, p, Fixed::fromRatio(1, rate), Fixed::fromRatio(int64_t(sim.tick()), rate),
              taiga::s2::started(sim, p.e) || res->moved,
              taiga::s2::sleeping(sim, p.e), taiga::s2::lost(sim, p.e), rate, res};
        auto* dynp = sim.world().tryGet<taiga::stage3::Dynasty>(p.e);
        if (!dynp) dynp = &sim.world().add<taiga::stage3::Dynasty>(p.e);
        auto& dyn = *dynp;
        c.dyn = dynp;
        c.nat = sim.world().resource<taiga::stage3::Nature>();
        if (l.base == V2{}) l.base = p.b.p;

        bool pressAct = false, pressSwat = false, pressCall = false;
        for (const auto& e : sim.events()) {
            if (e.type != kEvAbility || e.a != p.e) continue;
            pressAct |= e.value == v["ability_act"];
            pressSwat |= e.value == v["ability_swat"];
            pressCall |= e.value == v["ability_call"];
        }
        // Game keys (main.js: F interact, E swat, H call): taiga_core raises taiga_key_<name>; this module owns
        // these three and lowers them once read.
        if (auto* keys = sim.world().tryGet<taiga::family::KeysComponent>(p.e)) {
            pressSwat |= keys->swat; pressAct |= keys->interact; pressCall |= keys->call;
            *keys = {};
        }
        // Flee timers are absolute times; a value in the past means the actor is free again.
        for (Actor* a : {&l.visitor, &l.pack[0], &l.pack[1], &l.pack[2]}) if (a->flee > Fixed{} && !a->active) a->flee = Fixed{};

        // dynasty.js conditions(): yield of game for the wildlife module and the sharing rule.
        bool marked = false;
        for (const auto& m : l.marks) marked |= st::dist(m.p, p.b.p) < fx(25);
        const bool sharing = wild(l) && together(c) && (!l.fished || l.feeds < 2 || l.care < fx(75));
        const bool dry = l.nature.outlook == 3;
        dyn.yield = (marked ? fx(114, 100) : fx(1)) * (dry ? fx(75, 100) : fx(1)) * (sharing ? fx(81, 100) : fx(1));
        dyn.sharing = sharing;
        {
            const bool frost = l.nature.outlook == 4;
            const int64_t ageCost = std::min<int64_t>(l.winters, 10);
            dyn.sleepCost = int32_t(18 + ageCost + (frost ? 10 : 0));
            dyn.drain = fx(1) + fx(35, 1000) * ageCost + (dry ? fx(35, 100) : Fixed{})
                        + (frost && taiga::s2::winter(sim) ? fx(65, 100) : Fixed{});
        }

        nature(c);
        if (!c.lost) {
            progress(c);
            annualGoal(c);
            prepare(c);
            if (pressCall && !(adult(l) && !l.paired) && !l.alert && !busy(c)) {
                l.following = !l.following;
                say(c, l.following ? "Семья идёт на зов" : village(c) ? "Семья возвращается в лагерь" : "Семья возвращается на поляну");
            }
            companions(c);
            scanTrees(c);
            if (pressAct) act(c);
            swat(c, pressSwat);
            gesture(c);
            if (c.l.gesture) {
                // The gesture owns the bear's pose (dynasty.js writes p.x / p.z / p.yaw): Transform and facing.
                t->prevPos = t->pos;
                t->pos = Vec3{p.b.p.x, p.b.y, p.b.p.y};
                t->yaw = p.b.yaw;
                if (auto* u = sim.world().tryGet<Unit>(p.e)) u->facing = Vec3{st::sinTurns(p.b.yaw), {}, st::cosTurns(p.b.yaw)};
            }
        }
        {
            // main.js p.signal (any gesture holds the bear and slows nothing else), dynasty.js p.oldAge = smooth(6, 10, winters)
            auto* hold = sim.world().tryGet<taiga::BearHold>(p.e);
            if (!hold) hold = &sim.world().add<taiga::BearHold>(p.e);
            hold->gesture = hold->signal = l.gesture != 0;
            hold->oldAge = st::smooth(fx(6), fx(10), Fixed::fromInt(l.winters)).toDouble();
        }

        for (Actor* a : {&l.mother, &l.cub[0], &l.cub[1], &l.partner, &l.visitor, &l.pack[0], &l.pack[1], &l.pack[2]}) sync(c, *a);
        const Fixed mass = adult(l) ? fx(1) + aiverse::fxMin(fx(1, 10), fx(16, 1000) * l.winters)
                                    : fx(64, 100) + (l.hits > 0 ? fx(115, 1000) : Fixed{}) + fx(7, 100) * l.age;
        dyn.size = mass;
        dyn.care = wild(l) ? l.care : Fixed{};
        dyn.generation = int32_t(l.generation);
        dyn.winters = int32_t(l.winters);
        dyn.alert = int32_t(l.alert);
        dyn.grown = l.grown;
        taiga::family::storeLife(sim, p.e, l);
    }

    // The game's keys (game.json topDown.moduleActions -> this module's command): 0 swat E, 1 interact F, 2 call H.
    void command(GameCore& game, Simulation& sim, NativeState&, const Command& c) const override {
        if (c.player != 1 || c.param < 0 || c.param > 2) return;
        const Entity bear = taiga::findBear(game, sim);
        if (bear == kNullEntity) return;
        auto* k = sim.world().tryGet<taiga::family::KeysComponent>(bear);
        if (!k) k = &sim.world().add<taiga::family::KeysComponent>(bear);
        (c.param == 0 ? k->swat : c.param == 1 ? k->interact : k->call) = true;
    }

    // The bear stands still through it: BearHold.gesture holds taiga_core's controller (the engine Speed of the bear is x0).

    // Presentation for scripts/view/taiga.lua: the bear's gesture, the wolves' wind-up / leap / stagger, the cubs' climb.
    Json viewSnapshot(GameCore& game, Simulation& sim, uint8_t) const override {
        const auto* store = sim.world().resourceConst<NativeStore>();
        const auto ids = game.native().ids();
        size_t index = 0;
        while (index < ids.size() && ids[index] != "taiga_family") ++index;
        if (!store || index >= store->modules.size()) return Json();
        const NativeState& state = store->modules[index];
        const Entity bearE = taiga::findBear(game, sim);
        Life l = taiga::family::gatherLife(sim, bearE);
        const int rate = int(sim.tickRate());
        auto seconds = [&](Fixed f) { return Json::number(Real(f)); };
        Json out = Json::object();
        if (bearE != kNullEntity) out.set("bear", Json::string(std::to_string(bearE.packed())));   // handle 0 is a valid entity
        Json g = Json::object();
        static const char* const kNames[] = {"", "mark", "roar", "pair", "swat"};
        g.set("type", Json::string(kNames[std::clamp<int64_t>(l.gesture, 0, 5)]));
        g.set("t", seconds(l.gesture == gSwat ? Fixed::fromRatio(int64_t(sim.tick() - l.swat.started), rate) : l.gestureT));
        g.set("len", seconds(l.gesture == gSwat ? fx(72, 100) : l.gestureLen));
        g.set("side", Json::number(int64_t(l.swatSide)));
        g.set("approaching", Json::fromBool(l.approaching));
        out.set("gesture", g);
        Json actors = Json::array();
        for (const Actor* a : {&l.mother, &l.cub[0], &l.cub[1], &l.partner, &l.visitor, &l.pack[0], &l.pack[1], &l.pack[2]}) {
            if (!a->active || !a->entity) continue;
            Json j = Json::object();
            j.set("h", Json::string(std::to_string(a->entity)));   // handles exceed the Json fixed-point range
            j.set("role", Json::number(a->role));
            if (a->leap.attack) {
                const auto& def = leapDefs(rate).at(a->leap.attack);
                j.set("attack", seconds(Fixed::fromRatio(int64_t(sim.tick() - a->leap.started), rate)));
                j.set("wind", seconds(Fixed::fromRatio(int64_t(def.windup), rate)));
            }
            if (a->staggerT >= Fixed{}) { j.set("stagger", seconds(a->staggerT)); j.set("side", Json::number(a->staggerSide)); }
            if (a->onBark) j.set("tree", seconds(a->treeT));
            if (a->b.swim) j.set("swim", Json::fromBool(true));
            if (a->task) j.set("task", Json::number(a->task));
            actors.push(j);
        }
        out.set("actors", actors);

        // dynasty.js guide() and journal.js show(): the objective panel and the "Род" page (drawn by the HUD).
        Hero p;
        p.e = taiga::findBear(game, sim);
        if (const auto* t = p.e == kNullEntity ? nullptr : sim.world().tryGet<Transform>(p.e)) {
            p.b.p = {t->pos.x, t->pos.z}; p.b.y = t->pos.y; p.b.yaw = t->yaw;
            NativeState copy = state;
            taiga::MapGround ground(game, sim, copy);
            Ctx c{game, sim, copy, l, ground, p, Fixed::fromRatio(1, rate), Fixed::fromRatio(int64_t(sim.tick()), rate), true,
                  taiga::s2::sleeping(sim, p.e), taiga::s2::lost(sim, p.e), rate,
                  const_cast<taiga::family::LineageComponent*>(sim.world().tryGetConst<taiga::family::LineageComponent>(bearE))};
            const Guide g = guide(c);
            const char* stage = adult(l) ? (l.winters >= 7 ? "Старейшина" : "Взрослый") : "Медвежонок";
            Json gj = Json::object();
            gj.set("title", Json::string(g.title));
            gj.set("task", Json::string(g.task));
            gj.set("detail", Json::string(g.detail));
            gj.set("action", Json::string(g.action));
            if (g.target) { gj.set("x", Json::number(Real(g.at.x))); gj.set("z", Json::number(Real(g.at.y))); }
            gj.set("stage", Json::string(stage));
            gj.set("name", Json::string(taiga::family::kNames[l.name]));
            gj.set("event", Json::string(l.nature.outlook ? kOutlookNames[l.nature.outlook] : ""));
            out.set("guide", gj);

            // journal.js show(): which touch buttons the HUD offers (#interact, #swat, #familyCall); the view script
            // shows them with view.control_button. Carrying (p.carry) has no counterpart here: stage 4's working covers it.
            const auto* hold = sim.world().tryGetConst<taiga::BearHold>(p.e);
            const bool occupied = (hold && (hold->hunting || hold->working || hold->signal || hold->busy)) || climbKind(c) != 0 ||
                                  l.gesture != 0 || c.sleeping;
            const bool act = !g.action.empty() && !occupied;
            Json touch = Json::object();
            touch.set("act", Json::fromBool(act));
            touch.set("swat", Json::fromBool(act && !c.lost && (l.alert == 1 || l.alert == 3) && threat(c) != nullptr && !p.swim));
            touch.set("call", Json::fromBool(!((adult(l) && !l.paired) || l.alert || c.lost || occupied)));
            out.set("touch", touch);

            Json jr = Json::object();
            int64_t winters = l.winters, kills = l.kills, deeds = l.deeds;
            for (const auto& a : l.history) { winters += a.winters; kills += a.kills; deeds += a.deeds; }
            jr.set("generation", Json::string("Поколение " + std::to_string(l.generation) + "  /  " + taiga::family::kNames[l.name]));
            jr.set("subtitle", Json::string(std::string(stage) + "  ·  Метки " + std::to_string(l.marks.size()) + "  ·  Добыча " +
                                            std::to_string(l.kills) + "  ·  Защита " + std::to_string(l.repelled)));
            jr.set("years", Json::string(std::to_string(winters)));
            jr.set("kills", Json::string(std::to_string(kills)));
            jr.set("deeds", Json::string(std::to_string(deeds)));
            jr.set("questTitle", Json::string(g.task));
            jr.set("story", Json::string(g.detail));
            Json tasks = Json::array(), done = Json::array();
            auto item = [&](const char* name, bool ok) { tasks.push(Json::string(name)); done.push(Json::fromBool(ok)); };
            item("Уроки матери — дичь и рыба", l.age >= 2);
            item("Найти пару в лесу", l.paired);
            item("Подготовить берлогу до зимы", taiga::s2::denReady(sim));
            item("Встретить весну с медвежатами", l.born != 0);
            if (l.born) {
                item("Накормить малышей дважды", l.feeds >= 2); item("Научить ловить рыбу", l.fished);
                item("Поплавать вместе", l.swam); item("Показать, как лазать по деревьям", l.climbed);
                item("Защитить медвежат от волка", l.guarded); item("Пережить зиму с малышами", l.winters > l.born);
            }
            item("Вырастить наследников", l.grown);
            item("Дополнительно · защитить три метки", l.marks.size() >= 3 && l.repelled > 0);
            jr.set("tasks", tasks);
            jr.set("done", done);
            // tales: the incident, the year and the hibernation cost; the settlement lines of stage 4 go between
            // these and the chronicle (logs, then the ancestors, latest first).
            Json tales = Json::array(), chronicle = Json::array();
            if (l.nature.kind) tales.push(Json::string(std::string(kIncidentName[l.nature.kind]) + ". " + kIncidentFullTip[l.nature.kind]));
            tales.push(Json::string(std::string(kOutlookNames[l.nature.outlook]) + ". " + kOutlookEffects[l.nature.outlook]));
            const auto* ce = sim.world().tryGetConst<taiga::stage4::CampEffect>(p.e);
            const int64_t insulation = ce ? ce->insulation : 0;
            const int64_t cost = int64_t(taiga::stage3::dynasty(sim.world(), p.e).sleepCost) - insulation;
            tales.push(Json::string("Для спячки нужно " + std::to_string(cost + 6) + "% сытости." +
                                    (insulation ? " Тепло берлоги экономит " + std::to_string(insulation) + "%." : "")));
            for (const auto& line : l.logs) chronicle.push(Json::string(line));
            for (auto it = l.history.rbegin(); it != l.history.rend(); ++it)
                chronicle.push(Json::string(std::string(taiga::family::kNames[it->name]) + " · зим " + std::to_string(it->winters) + " · меток " +
                                            std::to_string(it->marks) + " · добыча " + std::to_string(it->kills) + " · дел года " + std::to_string(it->deeds)));
            jr.set("tales", tales);
            jr.set("chronicle", chronicle);
            Json inherit = Json::array();
            if (l.grown) {
                static const char* const kAccusative[] = {"Бурого", "Искру", "Кедра", "Росу", "Грома"};
                for (int i = 0; i < 2; ++i) {
                    Json h = Json::object();
                    h.set("index", Json::number(int64_t(i)));
                    h.set("name", Json::string(taiga::family::kNames[l.cubs[i]]));
                    h.set("text", Json::string(std::string("Играть за ") + kAccusative[l.cubs[i]]));
                    inherit.push(h);
                }
            }
            jr.set("inherit", inherit);
            out.set("journal", jr);
        }
        return out;
    }

    // Rules command "heir" (index 0 / 1): the grown cub becomes the hero (dynasty.js succeed).
    bool scriptCommand(GameCore& game, Simulation& sim, NativeState& state, const ScriptCommandDef& def, const Command& cmd) const override {
        if (def.id != "heir") return false;
        const Entity bearE = taiga::findBear(game, sim);
        Life l = taiga::family::gatherLife(sim, bearE);
        if (!l.grown) return false;
        const int k = scriptArgIndex(def, "cub");
        const int index = k >= 0 && size_t(k) < cmd.args.size() ? int(cmd.args[size_t(k)]) : 0;
        if (index < 0 || index > 1) return false;
        for (Actor* a : {&l.mother, &l.cub[0], &l.cub[1], &l.partner, &l.visitor, &l.pack[0], &l.pack[1], &l.pack[2]})
            if (a->entity) taiga::removeUnit(sim, Entity::fromPacked(a->entity));
        Life child = taiga::family::succeed(l, index);
        game.postMessage(sim, 1, std::string("Наследство рода — лагерь и метки. Предок — ") + taiga::family::kNames[l.name], {}, 4.4f);
        for (Actor* a : {&child.mother, &child.cub[0], &child.cub[1], &child.partner, &child.visitor, &child.pack[0], &child.pack[1], &child.pack[2]}) *a = Actor{};
        taiga::family::storeLife(sim, bearE, child);
        (void)state;
        return true;
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaFamily() { return std::make_unique<Family>(); }
