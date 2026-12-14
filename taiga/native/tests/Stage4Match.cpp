// Match test of the stage 4 modules on the real engine: loads taiga/ (rules, generated map, all native modules),
// orders a wall next to the bear, delivers and builds it, starts and cancels an expedition, and checks that a
// serialized save restores the modules' state bit for bit. Build target taiga_stage4_match (native/CMakeLists.txt);
// run: taiga_stage4_match <project dir>.
#include "../construction/Settlement.h"
#include "../journeys/Persist.h"
#include "../core/TaigaWorld.h"
#include "engine/data/JsonCompose.h"
#include "engine/game/Components.h"
#include "engine/game/GameCore.h"
#include "engine/game/Script.h"
#include "engine/game/Tiles.h"
#include "engine/sim/CommonComponents.h"
#include "engine/sim/Simulation.h"
#include <cstdio>
#include <fstream>
#include <iterator>

using namespace aiverse;
namespace b = taiga::build;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static const game::NativeState* moduleState(game::GameCore& game, Simulation& sim, const std::string& id) {
    const auto ids = game.native().ids();
    const auto* store = sim.world().resourceConst<game::NativeStore>();
    for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == id && store && i < store->modules.size()) return &store->modules[i];
    return nullptr;
}
static void send(game::GameCore& game, Simulation& sim, const std::string& id, std::vector<int64_t> args = {}) {
    Command c;
    c.player = 1; c.type = game::kCmdScript; c.tick = sim.tick() + 1;
    c.param = game.scripts()->findCommand(id);
    c.args = std::move(args);
    if (c.param < 0) { std::printf("FAIL unknown command %s\n", id.c_str()); ++failures; return; }
    sim.submit(c);
}
static Real var(game::GameCore& game, Simulation& sim, const char* name) {
    const auto& v = game.state(sim).trig.vars;
    const auto it = v.find(name);
    return it == v.end() ? Real{} : it->second;
}

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: taiga_stage4_match <project dir>\n"); return 2; }
    const std::string dir = argv[1];
    auto read = [&](const std::string& p, std::string& out) {
        std::ifstream f(dir + "/" + p, std::ios::binary);
        if (!f) return false;
        out.assign(std::istreambuf_iterator<char>(f), {});
        return true;
    };
    const Json manifest = Json::parseFile(dir + "/game.json");
    Json map = Json::parseFile(dir + "/" + manifest["maps"][size_t(0)].getStr("file"));
    std::string err;
    if (!game::applyTilesToMap(map, read, &err)) { std::printf("map: %s\n", err.c_str()); return 1; }
    Json rules = readComposedJson(dir + "/" + manifest.getStr("rules", "rules.json"), fileReader());
    if (!game::embedScripts(rules, map, read, &err)) { std::printf("rules: %s\n", err.c_str()); return 1; }

    SimConfig cfg;
    cfg.seed = 3;
    auto makeSim = [&] { auto s = std::make_unique<Simulation>(cfg, std::make_unique<game::GameCore>()); s->setup(rules, map); return s; };
    auto simPtr = makeSim();
    Simulation& sim = *simPtr;
    auto& game = static_cast<game::GameCore&>(sim.module());
    for (int i = 0; i < 20; ++i) sim.step();
    const Entity bear = taiga::findBear(game, sim);
    CHECK(bear != kNullEntity);
    if (bear == kNullEntity) return 1;
    auto bearPos = [&] { return sim.world().get<Transform>(bear).pos; };
    auto teleport = [&](Vec3 p) { auto& t = sim.world().get<Transform>(bear); p.y = game.groundHeight(sim, p); t.pos = t.prevPos = p; };
    std::printf("bear at map (%.2f, %.2f)\n", bearPos().x.toDouble(), bearPos().z.toDouble());
    CHECK(moduleState(game, sim, "taiga_construction") && moduleState(game, sim, "taiga_journeys"));
    CHECK(var(game, sim, "taiga_stock_logs") == Real::fromInt(3));

    // 1. Order a wall: try points around the bear until one passes the placement check.
    const Vec3 start = bearPos();
    size_t lots = 0;
    for (int k = 0; k < 16 && lots == 0; ++k) {
        const Real a = Real::fromRatio(k, 16);
        const Vec3 at{start.x + fxCosTurns(a) * 4_fx, Real{}, start.z + fxSinTurns(a) * 4_fx};
        send(game, sim, "build_wall", {q16(at.x), q16(at.z)});
        sim.step(); sim.step();
        lots = b::read(*moduleState(game, sim, "taiga_construction")).lots.size();
    }
    CHECK(lots == 1);
    if (lots != 1) { std::printf("%d failure(s)\n", failures); return 1; }
    auto camp = b::read(*moduleState(game, sim, "taiga_construction"));
    CHECK(camp.village && var(game, sim, "taiga_village") == 1_fx);
    CHECK(var(game, sim, "taiga_build_orders") == 1_fx);

    // 2. Walk to the entrance (teleport), deliver and build: 3.3 s at strength 0.
    const auto& lot = camp.lots[0];
    teleport(Vec3{lot.workX + Real::fromInt(64), Real{}, lot.workZ + Real::fromInt(96)});
    sim.step();
    send(game, sim, "taiga_labor");
    for (int i = 0; i < 3; ++i) sim.step();
    camp = b::read(*moduleState(game, sim, "taiga_construction"));
    CHECK(camp.lots[0].paid && camp.job == b::Job::Build);
    CHECK(camp.stock[0] == 1 && camp.stock[1] == 4);
    for (int i = 0; i < int(sim.tickRate()) * 4; ++i) sim.step();
    camp = b::read(*moduleState(game, sim, "taiga_construction"));
    CHECK(camp.lots[0].progress >= 1_fx && camp.job == b::Job::None);
    CHECK(game.unitsOf(sim, -1, game.rules().findType("wall")).size() == 1);
    CHECK(game.unitsOf(sim, -1, game.rules().findType("build_site")).empty());
    CHECK(!game.unitsOf(sim, -1, game.rules().findType("supply_logs")).empty() ||
          !game.unitsOf(sim, -1, game.rules().findType("supply_branches")).empty() ||
          !game.unitsOf(sim, -1, game.rules().findType("supply_grass")).empty());
    const Real scoops = var(game, sim, "taiga_scoops");
    const auto practice = taiga::trips::read(*moduleState(game, sim, "taiga_journeys")).skills.practice[taiga::skills::kStrength];
    std::printf("strength practice after the wall: %.2f (scoops left %.0f)\n", practice.toDouble(), scoops.toDouble());
    CHECK(practice >= Real::fromInt(12));  // 8 strokes x 1.5

    // 3. An expedition starts, shows its arrow and can be cancelled.
    send(game, sim, "trip_falls");
    sim.step(); sim.step();
    CHECK(var(game, sim, "taiga_trip") == 1_fx && var(game, sim, "taiga_trip_stage") == 1_fx);
    std::printf("falls destination arrow at world (%.1f, %.1f)\n", var(game, sim, "taiga_trip_x").toDouble(), var(game, sim, "taiga_trip_z").toDouble());

    // 4. Save and restore: the modules' state survives and the runs stay in step.
    const std::string bytes = sim.serialize();
    auto copy = makeSim();
    std::string why;
    CHECK(copy->deserialize(bytes, &why));
    for (int i = 0; i < 100; ++i) { sim.step(); copy->step(); }
    CHECK(sim.checksum() == copy->checksum());
    auto& game2 = static_cast<game::GameCore&>(copy->module());
    CHECK(b::read(*moduleState(game2, *copy, "taiga_construction")).lots == b::read(*moduleState(game, sim, "taiga_construction")).lots);
    send(game, sim, "trip_cancel");
    sim.step(); sim.step();
    CHECK(var(game, sim, "taiga_trip") == Real{});

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("stage 4 match test passed\n");
    return 0;
}
