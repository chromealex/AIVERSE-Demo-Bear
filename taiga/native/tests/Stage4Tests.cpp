// Unit tests of the stage 4 policies (construction queue, skills, expeditions, persistence, legacy import).
// Parity values come from the original docs/world.js and docs/journeys.js (node, see tools/aiverse/test-native.sh).
// No GameCore: the world is a flat meadow with optional water and obstacles given by lambdas.
#include "../construction/Planning.h"
#include "../construction/Village.h"
#include "../journeys/Persist.h"
#include "../save/Migrations.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace taiga;
using aiverse::Real;
using aiverse::operator""_fx;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
static bool near(Real a, double b, double eps = 1e-2) { return std::fabs(a.toDouble() - b) < eps; }

static build::SiteQuery meadow(double waterBelowZ = -1e9) {
    build::SiteQuery q;
    q.bank = [=](Real, Real z) { return z.toDouble() < waterBelowZ ? -1_fx : 20_fx; };
    q.ground = [](Real, Real) { return 1_fx; };
    q.clearance = [](Real, Real) { return 4_fx; };
    return q;
}

static void parity() {
    CHECK(terrain::hash(3, 5, 359) == 1356344575u);
    CHECK(terrain::hash(-7, 2, 359) == 3557548641u);
    CHECK(terrain::hash(0, 0, 233) == 3240048782u);
    CHECK(terrain::hash(123, -45, 8729) == 230550359u);
    terrain::Random r(terrain::hash(3, 5, 359));
    const double want[4] = {0.8681310606189072, 0.0897446593735367, 0.46521170902997255, 0.7560410879086703};
    for (double w : want) CHECK(near(r.next(), w, 1e-4));
    const auto p = terrain::pool(1, 2);
    CHECK(near(p.x, 147.16398604907585, 0.02) && near(p.z, 168));
    const auto l = terrain::pond(-1, 3);
    CHECK(near(l.x, -35.00044069946367, 0.01) && near(l.z, 275.83569709865253, 0.01));
    trips::World w;
    w.bank = [](Real, Real) { return 20_fx; };
    w.ground = [](Real, Real) { return 1_fx; };
    w.clearance = [](Real, Real) { return 4_fx; };
    const double falls[3][2] = {{-75.56514148354029, 4}, {-77.41777374360782, 86}, {35.29565232180354, 168}};
    for (int n = 0; n < 3; ++n) {
        const auto d = trips::destination(w, {0_fx, 0_fx}, trips::kFalls, n);
        CHECK(near(d.x, falls[n][0], 0.05) && near(d.z, falls[n][1], 0.05));
    }
    const auto marsh = trips::destination(w, {10_fx, -20_fx}, trips::kMarsh, 0);
    CHECK(near(marsh.x, -44.999951032753515, 0.05) && near(marsh.z, 111.83569709865256, 0.05));
}

static void placement() {
    const auto q = meadow(-5);
    build::Bear bear{0_fx, 0_fx, 0_fx};
    std::vector<build::Lot> lots;
    auto c = build::blueprint(q, bear, lots, {}, build::kWall, 4_fx, 0_fx, Real{});
    CHECK(c.ok());
    CHECK(c.lot.workX != Real{} || c.lot.workZ != Real{});
    CHECK(build::blueprint(q, bear, lots, {}, build::kWall, 9_fx, 0_fx, Real{}).error == "Подойдите ближе · максимум 6,5 м");
    CHECK(build::blueprint(q, bear, lots, {}, build::kBed, 0_fx, -6_fx, Real{}).error == "Здесь вода. Выберите сухое место");
    CHECK(build::blueprint(q, bear, lots, {}, build::kWall, 0_fx, 1_fx, Real{}).error == "Отодвиньте постройку от медведя");
    lots.push_back(c.lot);
    CHECK(build::blueprint(q, bear, lots, {}, build::kBed, 4_fx, 0_fx, Real{}).error == "Место занято постройкой");
    // A second wall snaps end to end and is allowed to touch the first.
    auto w2 = build::blueprint(q, bear, lots, {}, build::kWall, 4_fx, 2_fx + aiverse::realFromDouble(.6), Real{});
    CHECK(w2.ok());
    build::Den den{true, 0_fx, 3_fx, Real{}};
    CHECK(build::blueprint(q, bear, {}, den, build::kStore, 1_fx, 3_fx, Real{}).error == "Оставьте свободный проход к берлоге");
    auto blocked = q;
    blocked.clearance = [](Real, Real) { return Real{}; };
    CHECK(build::blueprint(blocked, bear, {}, {}, build::kWall, 4_fx, 0_fx, Real{}).error == "Мешает дерево, камень или валежник");
}

static void queue() {
    const auto q = meadow();
    build::Settlement s;
    build::Outcome out;
    build::Bear bear{0_fx, 0_fx, 0_fx};
    auto c = build::blueprint(q, bear, s.lots, {}, build::kWall, 4_fx, 0_fx, Real{});
    CHECK(build::place(s, c, out));
    CHECK(s.village && out.villageFounded);
    build::Facts f;
    f.bear = {s.lots[0].workX, s.lots[0].workZ, Real{}};
    f.food = 50_fx;
    const Real dt = Real::fromRatio(1, 20);
    build::Input press{true}, idle{};
    auto hud = build::step(s, q, f, idle, dt, {}, out);
    CHECK(hud.action == "Построить");
    build::step(s, q, f, press, dt, {}, out);
    CHECK(s.lots[0].paid && s.job == build::Job::Build && s.walking);
    CHECK(s.stock[0] == 1 && s.stock[1] == 4 && s.stock[2] == 4);
    int scoops = 0;
    for (int i = 0; i < 20 * 4 && s.job == build::Job::Build; ++i) { build::Outcome o; build::step(s, q, f, idle, dt, {}, o); scoops += o.scoops; }
    CHECK(s.lots[0].progress >= 1_fx && s.job == build::Job::None);
    CHECK(scoops == 8);
    // A roof needs more logs than the stock has: a partial delivery, then the arrow asks for logs.
    auto r = build::blueprint(q, {0_fx, 0_fx, Real{}}, s.lots, {}, build::kRoof, -4_fx, 0_fx, m::pi());
    CHECK(r.ok());
    build::place(s, r, out);
    f.bear = {s.lots[1].workX, s.lots[1].workZ, Real{}};
    build::Outcome o;
    build::step(s, q, f, press, dt, {}, o);
    CHECK(!s.lots[1].paid && s.lots[1].delivered[0] == 1 && s.lots[1].delivered[1] == 4 && s.lots[1].delivered[2] == 1);
    CHECK(s.seek == 0 && s.stock[0] == 0);
    // Cancelling the order returns what was delivered.
    build::Outcome rm;
    CHECK(build::remove(s, 1, rm));
    CHECK(s.stock[0] == 1 && s.stock[1] == 4 && s.stock[2] == 4);
    // Gathering a supply node: 1.3 s, +4 branches, the cell is used up.
    s.seek = -1;
    std::vector<build::Node> nodes{{2, 3, 1, f.bear.x + 1_fx, f.bear.z, Real{}}};
    build::Outcome g;
    build::step(s, q, f, press, dt, nodes, g);
    CHECK(s.job == build::Job::Gather);
    for (int i = 0; i < 30; ++i) { build::Outcome o2; build::step(s, q, f, idle, dt, nodes, o2); }
    CHECK(s.stock[1] == 8 && s.used.size() == 1);
}

static void planning() {
    const auto q = meadow();
    build::Settlement s;
    build::Bear bear{0_fx, 0_fx, 0_fx};
    CHECK(build::open(q, bear, s, {}, false).empty());
    CHECK(s.plan && s.planKind == build::kPlanDen);   // no den yet: the panel starts on the den
    build::Den den{true, -20_fx, -20_fx, Real{}};
    build::choose(q, bear, s, den, build::kPlanWall);
    auto p = build::preview(q, bear, s, den);
    CHECK(p.enabled && p.reason == "Место свободно" && p.cost == "Брёвна 2   ·   Ветки 1" && p.ok == "В очередь");
    build::rotate(s, 1);
    CHECK(near(s.aimYaw, 0.3927));
    build::Outcome out;
    CHECK(build::confirm(q, bear, s, den, out));
    CHECK(s.lots.size() == 1 && s.plan);
    build::choose(q, bear, s, den, build::kPlanRemove);
    p = build::preview(q, bear, s, den);
    CHECK(p.enabled && p.reason == "Разобрать · Заслон" && p.ok == "Отменить заказ" && p.cost == "Материалы ещё не потрачены");
    build::aimAt(bear, s, 20_fx, 0_fx);
    CHECK(near(s.aimX, 6.7));
    build::finish(s, 0, out);
    CHECK(!s.plan && s.focus == 0 && !out.story.empty());
}

// village.js: the family plans a bed near the camp, gathers into the shared stock, pays it and builds it.
static void village() {
    const auto q = meadow();
    build::Settlement s;
    build::Outcome out;
    build::VillageOut vo;
    build::Bear bear{0_fx, 0_fx, 0_fx};
    build::Den den{true, -12_fx, -12_fx, Real{}};
    build::VillageFacts f;
    f.started = true; f.paired = true;
    f.helpers[0] = {true, false, 1_fx, 1_fx, build::kRolePartner};
    const Real dt = Real::fromRatio(1, 20);
    build::villageStep(s, s.camp, q, bear, den, f, dt, out, vo);
    CHECK(s.village && near(s.villageX, -12) && !vo.reports.empty());   // founded at the den
    int built = 0;
    for (int t = 0; t < 20 * 400 && !built; ++t) {
        f.clock = Real::fromRatio(t, 20);
        // the partner walks instantly: it reports arrival at whatever it was sent to last tick
        f.helpers[0].arrived = true;
        f.helpers[0].x = s.camp.crew[0].tx; f.helpers[0].z = s.camp.crew[0].tz;
        build::Outcome o;
        build::VillageOut v2;
        build::villageStep(s, s.camp, q, bear, den, f, dt, o, v2);
        for (const auto& a : s.lots) if (a.shared && a.progress >= 1_fx) built = a.kind == build::kBed ? 1 : 2;
    }
    CHECK(built == 1);
    CHECK(s.camp.next >= 1 && !s.used.empty());
    // A family site is not a player order, and removing it returns its cost to the camp.
    CHECK(build::orders(s).empty());
    const auto stockBefore = s.camp.stock;
    build::Outcome rm;
    CHECK(build::remove(s, 0, rm) && rm.messages[0] == "Площадка освобождена");
    CHECK(s.camp.stock[1] == stockBefore[1] + 2 && s.camp.stock[2] == stockBefore[2] + 3);
    // Persistence of the camp.
    s.camp.crew[0].haul = 2;
    aiverse::game::NativeState st;
    build::write(s, st);
    const auto back = build::read(st);
    CHECK(back.camp.crew[0].haul == 2 && back.camp.stock == s.camp.stock && back.camp.next == s.camp.next && back.camp.forest.size() == s.camp.forest.size());
}

static void caches() {
    const auto q = meadow();
    build::Settlement s;
    build::Lot store;
    store.kind = build::kStore; store.x = 0_fx; store.z = 0_fx; store.progress = 1_fx; store.workX = 2_fx;
    s.lots.push_back(store);
    build::Facts f;
    f.bear = {1_fx, 0_fx, Real{}};
    f.overflow = 12_fx;
    build::Outcome out;
    build::step(s, q, f, {}, Real::fromRatio(1, 20), {}, out);
    CHECK(near(s.lots[0].food, 12));
    f.food = 95_fx;
    build::Outcome eat;
    build::step(s, q, f, {true}, Real::fromRatio(1, 20), {}, eat);
    CHECK(near(eat.foodAdd, 5) && near(s.lots[0].food, 7));
    // Comfort: a bed near the den insulates, standing on it rests.
    build::Lot bed;
    bed.kind = build::kBed; bed.x = 1_fx; bed.z = 0_fx; bed.progress = 1_fx;
    s.lots.push_back(bed);
    f.den = {true, 3_fx, 3_fx, Real{}};
    build::Outcome comfy;
    build::step(s, q, f, {}, Real::fromRatio(1, 20), {}, comfy);
    CHECK(comfy.insulation == 3 && comfy.resting);
}

static void skillsTest() {
    skills::Progress p;
    CHECK(p.levelOf(skills::kHunting) == 0);
    CHECK(skills::train(p, skills::kHunting, 24_fx) == -1);
    CHECK(skills::train(p, skills::kHunting, 1_fx) == 1);
    CHECK(skills::train(p, skills::kHunting, 1000_fx) == 5);
    CHECK(near(p.practice[skills::kHunting], 400));
    CHECK(skills::train(p, skills::kHunting, 1_fx) == -1);
    CHECK(skills::effect(skills::kStrength, 3) == "Стройка +30% · защита +0,6 с");
}

static trips::World openWorld() {
    trips::World w;
    w.bank = [](Real x, Real) { return m::abs(x) < 3_fx ? -3_fx : 20_fx; };
    w.ground = [](Real, Real) { return 1_fx; };
    w.clearance = [](Real, Real) { return 4_fx; };
    return w;
}

static void expeditions() {
    const auto w = openWorld();
    trips::Atlas a;
    trips::Notes n;
    uint32_t tick = 1;
    const trips::Destination d{trips::kFalls, 100_fx, 0_fx, 0};
    CHECK(trips::start(a, d, {0_fx, 0_fx}, {0_fx, 0_fx}, tick++, n));
    CHECK(a.trip.active && trips::stageOf(a) == 1);
    trips::BearState b{100_fx, 2_fx, Real{}, false, false};
    trips::Notes n1;
    trips::step(w, a, b, Real::fromRatio(1, 20), false, tick++, n1);
    CHECK(!a.trip.back);
    trips::Notes n2;
    trips::step(w, a, b, Real::fromRatio(1, 20), true, tick++, n2);
    CHECK(a.trip.back && trips::stageOf(a) == 2);
    CHECK(trips::route(a, b).task == "Вернитесь за наградой");
    trips::Notes n3;
    trips::step(w, a, {1_fx, 1_fx, Real{}, false, false}, Real::fromRatio(1, 20), false, tick++, n3);
    trips::Notes n4;
    trips::step(w, a, {1_fx, 1_fx, Real{}, false, false}, Real::fromRatio(1, 20), false, tick++, n4);
    CHECK((n3.completed || n4.completed) && !a.trip.active);
    CHECK(a.counts[trips::kFalls] == 1 && a.sites.size() == 1);
    CHECK(a.log.quests.at(trips::questId(trips::kFalls)).status == aiverse::lib::mechanics::QuestStatus::Completed);
    // Repeatable: the next falls trip starts again.
    trips::Notes n5;
    CHECK(trips::start(a, d, {0_fx, 0_fx}, {0_fx, 0_fx}, tick++, n5));
    trips::Notes n6;
    CHECK(trips::cancel(a, tick++, n6) && !a.trip.active);

    // Marsh: first shore, the middle in deep water, the far shore, then home.
    trips::Atlas m2;
    trips::Notes s;
    CHECK(trips::start(m2, {trips::kMarsh, 0_fx, 50_fx, 0}, {0_fx, 0_fx}, {-30_fx, 0_fx}, tick++, s));
    const int side = m2.trip.side;
    auto go = [&](Real x, Real z) { trips::Notes o; trips::step(w, m2, {x, z, Real{}, false, false}, Real::fromRatio(1, 20), false, tick++, o); return o; };
    go(m::num(10 * side), 50_fx);
    CHECK(trips::stageOf(m2) == 2);
    go(m::num(10 * side), 50_fx);
    CHECK(trips::stageOf(m2) == 2);
    go(0_fx, 50_fx);
    CHECK(trips::stageOf(m2) == 3);
    go(m::num(-10 * side), 50_fx);
    CHECK(m2.trip.back);
    go(0_fx, 0_fx);
    go(0_fx, 0_fx);
    CHECK(!m2.trip.active && m2.counts[trips::kMarsh] == 1);
}

static void persistence() {
    const auto q = meadow();
    build::Settlement s;
    build::Outcome out;
    build::place(s, build::blueprint(q, {0_fx, 0_fx, Real{}}, s.lots, {}, build::kHut, 4_fx, 0_fx, Real{}), out);
    s.used = {build::cellId(-3, 4), build::cellId(5, -6)};
    s.stock = {7, 8, 9};
    aiverse::game::NativeState st;
    build::write(s, st);
    const auto back = build::read(st);
    CHECK(back.lots == s.lots && back.stock == s.stock && back.used == s.used && back.village == s.village);

    trips::Journeys j;
    j.skills.practice[skills::kScent] = 77_fx;
    trips::Notes n;
    trips::start(j.atlas, {trips::kStag, 50_fx, 60_fx, 2}, {0_fx, 0_fx}, {0_fx, 0_fx}, 5, n);
    aiverse::game::NativeState js;
    trips::write(j, js);
    const auto jb = trips::read(js);
    CHECK(near(jb.skills.practice[skills::kScent], 77));
    CHECK(jb.atlas.trip.active && jb.atlas.trip.trail == trips::kStag && jb.atlas.trip.n == 2);
    CHECK(trips::stageOf(jb.atlas) == 1 && jb.atlas.log.lastTick == 5);
    CHECK(save::upgrade(st, build::kSchema, save::constructionSteps()));
}

static void legacy() {
    const auto life = aiverse::Json::parse(R"({
      "winters": 3,
      "settlement": {"stock": [4, 1, 6], "year": 3, "used": {"2,-1": true, "x": true},
        "village": {"x": 5.5, "z": -2},
        "lots": [
          {"kind": "wall", "x": 3, "z": 1, "y": 0.9, "yaw": 0.5, "progress": 1, "work": {"x": 4.5, "z": 1, "yaw": 3.6}},
          {"kind": "store", "x": -2, "z": 4, "y": 1, "yaw": 0, "progress": 1, "food": 55, "work": {"x": -3, "z": 4, "yaw": 0}},
          {"kind": "roof", "x": 0, "z": 7, "progress": 0.4, "shared": true, "paid": true}
        ]},
      "atlas": {"counts": {"falls": 2, "ice": 1}, "sites": [{"kind": "falls", "x": 90, "z": 4}, {"kind": "ice", "x": -120, "z": 140}]},
      "practice": {"hunting": 80, "swimming": 30, "strength": 999}
    })");
    const auto imported = save::importLegacy(life);
    CHECK(imported.has_value());
    if (!imported) return;
    const auto s = build::read(imported->construction);
    CHECK(s.lots.size() == 2);                       // the village worker's roof stays with stage 3
    CHECK(s.lots[0].paid && s.lots[1].paid);         // v0 -> v1: costs were deducted at placement
    CHECK(near(s.lots[1].food, 40));                 // clamped to the cache size
    CHECK(s.stock[0] == 4 && s.stock[2] == 6 && s.used.size() == 1 && s.village);
    const auto j = trips::read(imported->journeys);
    CHECK(j.atlas.counts[trips::kFalls] == 2 && j.atlas.counts[trips::kIce] == 1 && j.atlas.sites.size() == 2);
    CHECK(j.skills.levelOf(skills::kHunting) == 2 && j.skills.levelOf(skills::kSwimming) == 1 && j.skills.levelOf(skills::kStrength) == 5);
    CHECK(!save::importLegacy(aiverse::Json::parse("[]")).has_value());
}

int main() {
    parity();
    placement();
    queue();
    caches();
    planning();
    village();
    skillsTest();
    expeditions();
    persistence();
    legacy();
    if (failures) { std::printf("%d check(s) failed\n", failures); return 1; }
    std::printf("stage 4 tests passed\n");
    return 0;
}
