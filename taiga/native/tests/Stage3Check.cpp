// Headless checks of stage 3 (taiga_wildlife, taiga_family) on the real project: the engine's Simulation + GameCore
// load taiga/game.json, rules.json and the map, then the scenarios below drive the bear and read the results.
//   taiga_stage3_check <taiga project dir>
// Built only with -DTAIGA_STAGE3_CHECK=ON (see native/CMakeLists.txt); exit code 0 = every check passed.
#include "../family/Life.h"
#include "../family/Components.h"
#include "../core/Components.h"
#include "../wildlife/Survival.h"
#include "../core/TaigaWorld.h"
#include "engine/core/NativeBytes.h"
#include "engine/data/JsonCompose.h"
#include "engine/game/GameCore.h"
#include "engine/game/MapGrid.h"
#include "engine/game/Tiles.h"
#include "engine/game/Script.h"
#include "engine/sim/CommonComponents.h"
#include "engine/sim/Simulation.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>

using namespace aiverse;
using namespace aiverse::game;
namespace st = taiga::steer;
using st::fx;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d %s | ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct Match {
    std::unique_ptr<Simulation> sim;
    GameCore* game = nullptr;
    std::string dir;
    explicit Match(const std::string& project, uint64_t seed = 7) : dir(project) {
        const Json manifest = Json::parseFile(project + "/game.json");
        Json map = Json::parseFile(project + "/" + manifest["maps"][size_t(0)].getStr("file"));
        Json rules = readComposedJson(project + "/" + manifest.getStr("rules", "rules.json"), fileReader());
        std::string err;
        auto read = [&](const std::string& p, std::string& out) {
            std::ifstream f(project + "/" + p, std::ios::binary);
            if (!f) return false;
            out.assign(std::istreambuf_iterator<char>(f), {});
            return true;
        };
        if (!applyTilesToMap(map, read, &err)) throw std::runtime_error(err);
        if (!embedScripts(rules, map, read, &err)) throw std::runtime_error(err);
        SimConfig cfg; cfg.seed = seed;
        sim = std::make_unique<Simulation>(cfg, std::make_unique<GameCore>());
        sim->setup(rules, map);
        game = static_cast<GameCore*>(&sim->module());
    }
    NativeState& state(const std::string& id) {
        const auto ids = game->native().ids();
        for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == id) return sim->world().resource<NativeStore>()->modules[i];
        throw std::runtime_error("module not loaded: " + id);
    }
    // stage 2's state (survival/Components.h), written here by the stub
    taiga::survival::Satiety& satiety() {
        auto* s = sim->world().tryGet<taiga::survival::Satiety>(bear());
        return s ? *s : sim->world().add<taiga::survival::Satiety>(bear());
    }
    taiga::survival::Year& year() {
        if (!sim->world().resource<taiga::survival::Year>()) sim->world().setResource<taiga::survival::Year>();
        return *sim->world().resource<taiga::survival::Year>();
    }
    Real food() { return taiga::s2::food(*sim, bear()); }
    void food(Real percent) { satiety().body.bodies[taiga::survival::kBearBody].hunger = taiga::s2::milli(percent); }
    void season(int s) { year().season = s; }
    void set(const char* n, Real v) { game->setVar(*sim, n, v); }
    Entity bear() { return taiga::findBear(*game, *sim); }
    // stage 3's public state (family/Components.h) and stage 1's hold flags
    int64_t caught() { return taiga::stage3::hunter(sim->world(), bear()).game; }
    void caught(int64_t n) { auto* h = sim->world().tryGet<taiga::stage3::Hunter>(bear()); (h ? *h : sim->world().add<taiga::stage3::Hunter>(bear())).game = n; }
    bool hunting() { const auto* h = sim->world().tryGetConst<taiga::BearHold>(bear()); return h && h->hunting; }
    int incident() { return taiga::stage3::nature(sim->world()).incident; }
    Transform& bearT() { return sim->world().get<Transform>(bear()); }
    std::vector<Entity> units(const char* type) { return game->unitsOf(*sim, -1, game->rules().findType(type)); }
    void steps(Real seconds, const std::function<void()>& each = {}) {
        const int n = int(((seconds * int64_t(sim->tickRate())).raw + 0x8000) >> 16);   // rounded
        for (int i = 0; i < n; ++i) { if (each) each(); sim->step(); }
    }
    void ability(const char* id) {
        const auto& ab = game->rules().types[size_t(game->rules().findType("bear"))].abilities;
        for (size_t i = 0; i < ab.size(); ++i) if (ab[i].id == id) {
            Command c; c.player = 1; c.type = kCmdDirectControlAbility; c.param = int64_t(i); c.tick = sim->tick();
            sim->submit(c);
        }
    }
    // a game key as game.json topDown.moduleActions sends it: taiga_family's command 32771 (0 swat, 1 interact, 2 call)
    void key(int param) {
        Command c; c.player = 1; c.type = 32771; c.param = param; c.tick = sim->tick();
        sim->submit(c);
    }
    // the family as the module sees it: lineage resource, actor components, the bear's gesture (ECS)
    taiga::family::Life life() { return taiga::family::gatherLife(*sim, bear()); }
    void life(const taiga::family::Life& l) { taiga::family::storeLife(*sim, bear(), l); }
    // Stage 2 runs too; the stub pins its components to a fixed day (started, food from 50, inboxes consumed) so
    // the stage 3 scenarios do not depend on the calendar.
    bool fed = false;
    void survivalStub() {
        auto& w = sim->world();
        year();
        if (auto* t = w.tryGet<taiga::survival::Trail>(bear())) t->started = true;
        else w.add<taiga::survival::Trail>(bear()).started = true;
        if (!fed) { fed = true; food(fx(50)); }
        auto& hunger = satiety().body.bodies[taiga::survival::kBearBody].hunger;
        if (auto* in = w.tryGet<taiga::survival::SatietyInbox>(bear())) {
            hunger = std::clamp<int64_t>(hunger + in->add - in->loss, 0, 100000);
            *in = {};
        }
        w.each<taiga::survival::SalmonCatch>([&](Entity, taiga::survival::SalmonCatch& c) { if (c.bite) { c.bite = false; satiety().fish += 1; } });
    }
};
static Real dist2(Transform& a, Transform& b) { return st::dist({a.pos.x, a.pos.z}, {b.pos.x, b.pos.z}); }

static void pool(const std::string& dir) {
    Match w(dir);
    w.steps(fx(2), [&] { w.survivalStub(); });
    const auto hares = w.units("hare"), deer = w.units("deer");
    CHECK(hares.size() == 9, "hares %zu", hares.size());
    CHECK(deer.size() == 4, "deer %zu", deer.size());
    for (auto e : hares) CHECK(dist2(w.sim->world().get<Transform>(e), w.bearT()) < fx(44), "hare too far");
    // Hares run from the bear: put one 2 m behind it and watch the gap grow.
    Entity h = hares.front();
    auto& t = w.sim->world().get<Transform>(h);
    t.pos = w.bearT().pos + Vec3{fx(2), {}, Real{}};
    t.pos.y = w.game->groundHeight(*w.sim, t.pos);
    w.steps(fx(1), [&] { w.survivalStub(); });
    CHECK(dist2(w.sim->world().get<Transform>(h), w.bearT()) > fx(3), "hare did not flee: %f", dist2(w.sim->world().get<Transform>(h), w.bearT()).toDouble());
    std::printf("pool: %zu hares, %zu deer\n", hares.size(), deer.size());
}

static void hunt(const std::string& dir) {
    Match w(dir);
    w.steps(fx(1), [&] { w.survivalStub(); });
    const Real before = w.food();
    Entity h = w.units("hare").front();
    auto place = [&] {
        auto& b = w.bearT();
        auto& t = w.sim->world().get<Transform>(h);
        const st::V2 at = st::V2{b.pos.x, b.pos.z} + st::forward(b.yaw) * fx(1);
        if (!w.hunting()) { t.pos = {at.x, w.game->groundHeight(*w.sim, {at.x, {}, at.y}), at.y}; }
    };
    for (int i = 0; i < 30 && !w.hunting() && w.caught() == 0; ++i) { place(); w.steps(Real::fromRatio(1, 30), [&] { w.survivalStub(); }); }
    CHECK(w.hunting() || w.caught() > 0, "no catch started");
    {   // the view snapshot names the bear and the prey (handles as decimal strings) while the catch runs
        const Json snap = w.game->native().viewSnapshot(*w.game, *w.sim, 1, "taiga_wildlife");
        const std::string bear = snap["bear"].str(), prey = snap["hunt"]["prey"].str();
        CHECK(bear == std::to_string(w.bear().packed()), "snapshot bear '%s' (%s)", bear.c_str(), snap.dump(-1).c_str());
        CHECK(prey == std::to_string(h.packed()), "snapshot prey '%s'", prey.c_str());
        const Json fam = w.game->native().viewSnapshot(*w.game, *w.sim, 1, "taiga_family");
        CHECK(fam["actors"].size() >= 1 && fam["bear"].str() == bear, "family snapshot %s", fam.dump(-1).c_str());
    }
    w.steps(fx(3), [&] { w.survivalStub(); });
    CHECK(w.caught() == 1, "game %lld", (long long)w.caught());
    CHECK(w.food() - before >= fx(28), "food %f -> %f", before.toDouble(), w.food().toDouble());
    CHECK(!w.hunting(), "still hunting");
    std::printf("hunt: food %.1f -> %.1f\n", before.toDouble(), w.food().toDouble());
}

static void growUp(const std::string& dir) {
    Match w(dir);
    w.steps(fx(1), [&] { w.survivalStub(); });
    CHECK(w.life().age == 0, "starts as a cub");
    CHECK(w.units("bear_adult").size() == 1, "mother %zu", w.units("bear_adult").size());
    w.satiety().fish = 1; w.caught(1);
    w.steps(fx(1), [&] { w.survivalStub(); });
    CHECK(w.life().age == 2, "grown after fish and game: %lld", (long long)w.life().age);
    w.steps(fx(8), [&] { w.survivalStub(); });
    CHECK(w.units("bear_adult").empty(), "mother left");
    std::printf("grow up: ok\n");
}

// The wolf pack incident against the bear (events.js pack + check-fight.mjs 'pack'): bites cost food, a swat drives
// the nearest wolf off with a recoil, a roar within 6.4 m sends the rest away and ends the incident.
static void packFight(const std::string& dir) {
    Match w(dir);
    w.steps(fx(1), [&] { w.survivalStub(); });
    auto l = w.life();
    l.age = 2; l.paired = true; l.nature.wait = Real{}; l.nature.last = 0; l.nature.bag.clear();
    w.life(l);
    w.season(1);   // winter: the pack is the only choice
    w.steps(Real::fromRatio(1, 10), [&] { w.survivalStub(); });
    CHECK(w.incident() == 3, "incident %d", w.incident());
    CHECK(w.units("wolf").size() == 3, "wolves %zu", w.units("wolf").size());
    const Real food = w.food();
    w.steps(fx(8), [&] { w.survivalStub(); w.season(1); });
    CHECK(w.food() < food, "no bite: %f", w.food().toDouble());
    {   // the ability button reaches the module as kEvAbility of the bear
        w.ability("call");
        bool seen = false;
        for (int i = 0; i < 3 && !seen; ++i) { w.sim->step(); for (auto& e : w.sim->events()) seen |= e.type == kEvAbility && e.a == w.bear(); }
        CHECK(seen, "no kEvAbility from the bear's button");
    }
    // Swat as soon as a wolf is close; then roar.
    int repelled = 0;
    for (int tries = 0; tries < 20 && w.life().alert == 3; ++tries) {
        w.ability("swat");
        w.steps(fx(1), [&] { w.survivalStub(); w.season(1); });
        repelled = int(w.life().repelled);
        if (repelled) { w.ability("act"); w.steps(fx(15, 10), [&] { w.survivalStub(); w.season(1); }); }
    }
    CHECK(repelled >= 1, "no swat landed");
    w.steps(fx(8), [&] { w.survivalStub(); w.season(1); });
    CHECK(w.life().alert == 0, "pack still there: alert %lld repelled %lld", (long long)w.life().alert, (long long)w.life().repelled);
    CHECK(w.incident() == 0, "incident not over");
    std::printf("pack: repelled %lld, food %.1f -> %.1f\n", (long long)w.life().repelled, food.toDouble(), w.food().toDouble());
}

// Cubs: born at the first spring after pairing, follow on call, a lone wolf comes for them and a roar ends it,
// then a grown litter lets the player pass the land to an heir (dynasty.js succeed).
static void lineage(const std::string& dir) {
    Match w(dir);
    w.steps(fx(1), [&] { w.survivalStub(); });
    auto l = w.life();
    l.age = 2; l.paired = true; l.nature.wait = fx(1000);
    w.life(l);
    w.year().years = 1;
    w.steps(fx(1), [&] { w.survivalStub(); });
    l = w.life();
    CHECK(l.born == 1 && l.winters == 1, "born %lld winters %lld", (long long)l.born, (long long)l.winters);
    CHECK(w.units("bear_cub").size() == 2, "cubs %zu", w.units("bear_cub").size());
    w.key(2);   // H
    w.steps(fx(4), [&] { w.survivalStub(); });
    CHECK(w.life().following, "family follows the H key");
    for (auto e : w.units("bear_cub")) CHECK(dist2(w.sim->world().get<Transform>(e), w.bearT()) < fx(8), "cub not near");
    l = w.life(); l.feeds = 1; w.life(l);
    w.steps(fx(1, 2), [&] { w.survivalStub(); });
    CHECK(w.life().alert == 1, "lone wolf alert %lld", (long long)w.life().alert);
    for (int i = 0; i < 40 && w.life().alert == 1; ++i) { w.ability("act"); w.steps(fx(1, 2), [&] { w.survivalStub(); }); }
    CHECK(w.life().guarded, "cubs not guarded");
    l = w.life(); l.fished = l.swam = l.climbed = true; l.feeds = 2; l.winters = 2; w.life(l);
    w.steps(fx(1, 2), [&] { w.survivalStub(); });
    CHECK(w.life().grown, "litter grown");
    {   // the journal page and the objective panel come with the family snapshot
        const Json fam = w.game->native().viewSnapshot(*w.game, *w.sim, 1, "taiga_family");
        const Json& j = fam["journal"];
        CHECK(j["inherit"].size() == 2 && j["inherit"][0]["text"].str() == "Играть за Искру", "inherit %s", j.dump(-1).c_str());
        CHECK(j["tasks"].size() == j["done"].size() && j["tasks"].size() == 12, "tasks %s", j["tasks"].dump(-1).c_str());
        CHECK(!fam["guide"]["title"].str().empty() && !j["story"].str().empty(), "guide %s", fam["guide"].dump(-1).c_str());
        CHECK(j["chronicle"].size() >= 1 && j["chronicle"][0].str().rfind("Наследники выросли", 0) == 0, "chronicle %s", j["chronicle"].dump(-1).c_str());
    }
    // heir: the rules command handled by taiga_family
    Command c; c.player = 1; c.type = kCmdScript; c.tick = w.sim->tick();
    CHECK(w.game->scripts() && w.game->scripts()->findCommand("heir") >= 0, "no heir command");
    c.param = w.game->scripts() ? w.game->scripts()->findCommand("heir") : 0;
    c.args = {1};
    w.sim->submit(c);
    w.steps(fx(1, 2), [&] { w.survivalStub(); });
    l = w.life();
    CHECK(l.generation == 2 && l.name == 2 && l.history.size() == 1, "generation %lld name %lld", (long long)l.generation, (long long)l.name);
    {
        const Json j = w.game->native().viewSnapshot(*w.game, *w.sim, 1, "taiga_family")["journal"];
        CHECK(j["chronicle"].size() == 2 && j["chronicle"][1].str().rfind("Кедр", 0) != 0 && j["chronicle"][0].str().rfind("Наследство рода", 0) == 0,
              "chronicle after heir %s", j["chronicle"].dump(-1).c_str());
    }
    std::printf("lineage: generation %lld, hero %s\n", (long long)l.generation, taiga::family::kNames[l.name]);
}

// Same seed, same inputs: the same outcome (fixed point, sim RNG only).
static void determinism(const std::string& dir) {
    auto run = [&] {
        Match w(dir, 11);
        w.steps(fx(20), [&] { w.survivalStub(); auto& b = w.bearT(); b.pos.x += Real::fromRatio(1, 30); b.pos.y = w.game->groundHeight(*w.sim, b.pos); });
        return w.sim->checksum();
    };
    const auto a = run(), b = run();
    CHECK(a == b, "checksums differ");
    std::printf("determinism: %016llx\n", (unsigned long long)a);
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "taiga";
    try {
        pool(dir); hunt(dir); growUp(dir); packFight(dir); lineage(dir); determinism(dir);
    } catch (const std::exception& e) { std::printf("ERROR %s\n", e.what()); return 2; }
    std::printf(failures ? "%d FAILED\n" : "all stage 3 checks passed\n", failures);
    return failures ? 1 : 0;
}
