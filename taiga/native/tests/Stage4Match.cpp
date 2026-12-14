// Match test of the stage 4 modules on the real engine: loads taiga/ (rules, generated map, all native modules),
// orders a wall next to the bear, delivers and builds it, starts and cancels an expedition, and checks that a
// serialized save restores the modules' state bit for bit. Build target taiga_stage4_match (native/CMakeLists.txt);
// run: taiga_stage4_match <project dir>.
#include <cmath>
#include "../construction/Ecs.h"
#include "../construction/Planning.h"
#include "../journeys/Ecs.h"
#include "../core/TaigaWorld.h"
#include "../core/Components.h"
#include "engine/data/JsonCompose.h"
#include "engine/game/Components.h"
#include "engine/game/GameCore.h"
#include "engine/game/Script.h"
#include "engine/game/Tiles.h"
#include "engine/game/DirectControl.h"
#include "engine/sim/CommonComponents.h"
#include "engine/sim/Simulation.h"
#include <cmath>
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
static Json moduleActions;   // game.json topDown.moduleActions
// A game key as the client sends it: every topDown.moduleActions entry of its InputFlow action (e.g. "TaigaPlan").
static void gameKey(Simulation& sim, const char* action) {
    int sent = 0;
    for (size_t i = 0; i < moduleActions.size(); ++i) {
        const Json& a = moduleActions[i];
        if (a.getStr("action") != action) continue;
        Command c;
        c.player = 1; c.type = uint16_t(a.getInt("command")); c.tick = sim.tick() + 1; c.param = int32_t(a.getInt("param", 0));
        sim.submit(c);
        ++sent;
    }
    if (!sent) { std::printf("FAIL no module action %s\n", action); ++failures; }
}
static void steer(Simulation& sim, int angle, int mag) {
    Command c;
    c.player = 1; c.type = game::kCmdDirectControl; c.tick = sim.tick() + 1;
    direct_control::Input in; in.moveAngle = angle; in.moveMag = mag;
    c.param = direct_control::pack(in);
    sim.submit(c);
}
static taiga::build::Settlement camp2(game::GameCore& game, Simulation& sim) {   // the camp as the World holds it
    return taiga::build::load(game, sim, taiga::findBear(game, sim));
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
    moduleActions = manifest["topDown"]["moduleActions"];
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
    CHECK(camp2(game, sim).stock[0] == 3);

    // 1. Order a wall: try points around the bear until one passes the placement check.
    const Vec3 start = bearPos();
    size_t lots = 0;
    for (int k = 0; k < 16 && lots == 0; ++k) {
        const Real a = Real::fromRatio(k, 16);
        const Vec3 at{start.x + fxCosTurns(a) * 4_fx, Real{}, start.z + fxSinTurns(a) * 4_fx};
        send(game, sim, "build_wall", {q16(at.x), q16(at.z)});
        sim.step(); sim.step();
        lots = camp2(game, sim).lots.size();
    }
    CHECK(lots == 1);
    if (lots != 1) { std::printf("%d failure(s)\n", failures); return 1; }
    auto camp = camp2(game, sim);
    CHECK(camp.village && sim.world().resourceConst<taiga::stage4::Village>()->founded);
    CHECK(taiga::build::orders(camp).size() == 1);
    {   // ECS: the site is a wall entity under construction carrying LotData; the camp is an entity; no module state
        const Entity site = Entity::fromPacked(camp.lots[0].entity);
        auto& w = sim.world();
        CHECK(w.alive(site) && w.has<b::LotData>(site) && w.has<game::Construction>(site));
        CHECK(w.get<game::Unit>(site).type == game.rules().findType("wall") && (w.get<game::Unit>(site).flags & game::kUnitUnderConstruction));
        CHECK(game.unitsOf(sim, -1, game.rules().findType("camp")).size() == 1);
        CHECK(moduleState(game, sim, "taiga_construction")->values.empty() && moduleState(game, sim, "taiga_construction")->arrays.empty());
        CHECK(game.state(sim).players[1].stock[size_t(b::resourceIndex(game)[0])] == Real::fromInt(3));
    }

    // 2. Walk to the entrance (teleport), deliver and build: 3.3 s at strength 0.
    const auto lot = camp.lots[0];
    teleport(Vec3{lot.workX + Real::fromInt(400), Real{}, lot.workZ + Real::fromInt(400)});
    sim.step();
    send(game, sim, "taiga_labor");
    for (int i = 0; i < 3; ++i) sim.step();
    camp = camp2(game, sim);
    CHECK(camp.lots[0].paid && camp.job == b::Job::Build && camp.walking);
    for (int i = 0; i < int(sim.tickRate()); ++i) sim.step();   // the approach path ends on the work spot
    {
        const Vec3 p = bearPos();
        const auto now = camp2(game, sim);
        std::printf("bear (%.3f, %.3f) work (%.3f, %.3f) path end (%.3f, %.3f) walking %d\n", p.x.toDouble(), p.z.toDouble(),
                    (lot.workX + Real::fromInt(400)).toDouble(), (lot.workZ + Real::fromInt(400)).toDouble(),
                    (now.path.endX + Real::fromInt(400)).toDouble(), (now.path.endZ + Real::fromInt(400)).toDouble(), int(now.walking));
        CHECK(fxAbs(p.x - (lot.workX + Real::fromInt(400))) < Real::fromRatio(1, 20) && fxAbs(p.z - (lot.workZ + Real::fromInt(400))) < Real::fromRatio(1, 20));
    }
    CHECK(camp.stock[0] == 1 && camp.stock[1] == 4);
    for (int i = 0; i < int(sim.tickRate()) * 4; ++i) sim.step();
    camp = camp2(game, sim);
    CHECK(camp.lots[0].progress >= 1_fx && camp.job == b::Job::None);
    CHECK(game.unitsOf(sim, -1, game.rules().findType("wall")).size() == 1);
    CHECK(Entity::fromPacked(camp.lots[0].entity) == Entity::fromPacked(lot.entity) && !sim.world().has<game::Construction>(Entity::fromPacked(lot.entity)));
    CHECK(sim.world().has<game::ColliderShape>(Entity::fromPacked(lot.entity)));   // the finished wall is an obstacle
    CHECK(!game.unitsOf(sim, -1, game.rules().findType("supply_logs")).empty() ||
          !game.unitsOf(sim, -1, game.rules().findType("supply_branches")).empty() ||
          !game.unitsOf(sim, -1, game.rules().findType("supply_grass")).empty());
    const Real scoops = taiga::trips::data(sim, taiga::findBear(game, sim)).scoops;
    const auto practice = taiga::trips::load(sim, taiga::findBear(game, sim)).skills.practice[taiga::skills::kStrength];
    std::printf("strength practice after the wall: %.2f (scoops left %.0f)\n", practice.toDouble(), scoops.toDouble());
    CHECK(practice >= Real::fromInt(12));  // 8 strokes x 1.5

    // 3. An expedition starts, shows its arrow and can be cancelled.
    send(game, sim, "trip_falls");
    sim.step(); sim.step();
    {
        const auto* trip = sim.world().resourceConst<taiga::stage4::Trip>();
        CHECK(trip && trip->trail == 0 && trip->stage == 1);
        if (trip) std::printf("falls destination arrow at map (%.1f, %.1f)\n", trip->x.toDouble(), trip->z.toDouble());
    }

    // 4. Save and restore: the modules' state survives and the runs stay in step.
    const std::string bytes = sim.serialize();
    auto copy = makeSim();
    std::string why;
    CHECK(copy->deserialize(bytes, &why));
    if (!why.empty()) std::printf("restore: %s\n", why.c_str());
    for (int i = 0; i < 100; ++i) { sim.step(); copy->step(); }
    CHECK(sim.checksum() == copy->checksum());
    auto& game2 = static_cast<game::GameCore&>(copy->module());
    CHECK(camp2(game2, *copy).lots == camp2(game, sim).lots && camp2(game2, *copy).stock == camp2(game, sim).stock);
    {
        const auto a = taiga::trips::load(*copy, taiga::findBear(game2, *copy)), c = taiga::trips::load(sim, taiga::findBear(game, sim));
        CHECK(a.skills.practice == c.skills.practice && a.atlas.counts == c.atlas.counts && a.areas.size() == c.areas.size() &&
              a.atlas.trip.active == c.atlas.trip.active && a.tracking == c.tracking);
        CHECK(moduleState(game, sim, "taiga_journeys")->values.empty());
    }
    send(game, sim, "trip_cancel");
    sim.step(); sim.step();
    CHECK(sim.world().resourceConst<taiga::stage4::Trip>()->trail == -1);

    // 5. Planning with the V key: the bear stands still under the stick, the panel previews the aim, a bed is
    //    queued with the confirm command, V again closes the panel; G (labor) is a game key too.
    gameKey(sim, "TaigaPlan");
    sim.step(); sim.step();
    auto plan = camp2(game, sim);
    CHECK(plan.plan);
    const Vec3 still = bearPos();
    const double yaw = sim.world().get<taiga::BearMotion>(taiga::findBear(game, sim)).ctl.p.yaw, fx = std::cos(yaw), fz = -std::sin(yaw);
    auto along = [&](const b::Settlement& a, const b::Settlement& c) {   // aim shift along the bear's forward
        return (c.aimX - a.aimX).toDouble() * fx + (c.aimZ - a.aimZ).toDouble() * fz;
    };
    steer(sim, 32768, 1000);   // screen stick up = forward
    for (int i = 0; i < 6; ++i) sim.step();
    CHECK(fxAbs(bearPos().x - still.x) < Real::fromRatio(1, 100) && fxAbs(bearPos().z - still.z) < Real::fromRatio(1, 100));
    auto moved = camp2(game, sim);
    std::printf("stick moved the aim %.2f m ahead\n", along(plan, moved));
    CHECK(along(plan, moved) > 0.3 || !moved.plan);
    steer(sim, 0, 0);
    sim.step(); sim.step();
    plan = camp2(game, sim);
    send(game, sim, "plan_nudge", {1});   // S: 0.32 m back
    sim.step(); sim.step();
    moved = camp2(game, sim);
    CHECK(std::abs(along(plan, moved) + 0.32) < 0.01);
    send(game, sim, "plan_kind", {int64_t(b::kPlanBed)});
    sim.step(); sim.step();
    Json view = game.native().viewSnapshot(game, sim, 1, "taiga_construction");
    std::printf("plan panel: %s | %s | %s\n", view["plan"]["reason"].str().c_str(), view["plan"]["cost"].str().c_str(), view["plan"]["ok"].str().c_str());
    CHECK(view["plan"]["open"].boolean() && view["plan"]["kind"].integer() == b::kPlanBed);
    CHECK(view["plan"]["cost"].str() == "Ветки 2   ·   Трава 3");
    const size_t lotsBefore = camp2(game, sim).lots.size();
    if (view["plan"]["enabled"].boolean()) {
        send(game, sim, "plan_confirm");
        sim.step(); sim.step();
        CHECK(camp2(game, sim).lots.size() == lotsBefore + 1);
    }
    gameKey(sim, "TaigaPlan");
    sim.step(); sim.step();
    CHECK(!camp2(game, sim).plan);
    std::printf("den placed: %d\n", int(var(game, sim, "taiga_den").floorInt()));
    if (var(game, sim, "taiga_den") == Real{}) {   // B before the den has a site: the plan (main.js openPlan), B closes it
        gameKey(sim, "TaigaBuild");
        sim.step(); sim.step();
        CHECK(camp2(game, sim).plan);
        gameKey(sim, "TaigaBuild");
        sim.step(); sim.step();
        CHECK(!camp2(game, sim).plan);
    }
    view = game.native().viewSnapshot(game, sim, 1, "taiga_construction");
    std::printf("hint: %s | action: %s\n", view["message"].str().c_str(), view["action"].str().c_str());

    // 6. N follows the scent, J counts a book press; the field book pages come from the view snapshot.
    gameKey(sim, "TaigaTrack");
    gameKey(sim, "TaigaJournal");
    gameKey(sim, "TaigaExpeditions");
    gameKey(sim, "TaigaTown");
    sim.step(); sim.step();
    CHECK(taiga::trips::load(sim, taiga::findBear(game, sim)).tracking);
    Json book = game.native().viewSnapshot(game, sim, 1, "taiga_journeys");
    std::printf("guide: %s · %s | %s\n", book["guide"]["title"].str().c_str(), book["guide"]["task"].str().c_str(), book["tripStats"].str().c_str());
    CHECK(game.native().viewSnapshot(game, sim, 1, "taiga_construction")["townKey"].integer() == 1);
    CHECK(taiga::build::builder(sim, taiga::findBear(game, sim)).keys == 0 && taiga::trips::data(sim, taiga::findBear(game, sim)).keys == 0);
    {   // no trigger variables of this stage (vars only for HUD display; none of stage 4's are used there)
        int own = 0;
        for (const auto& [name, value] : game.state(sim).trig.vars)
            for (const char* p : {"taiga_stock", "taiga_build", "taiga_village", "taiga_trip", "taiga_skill", "taiga_worker",
                                  "taiga_insulation", "taiga_resting", "taiga_sheltered", "taiga_scoops", "taiga_modal",
                                  "taiga_busy", "taiga_planning", "taiga_working", "taiga_guide", "taiga_area", "taiga_tracking", "taiga_key"})
                if (name.rfind(p, 0) == 0) { std::printf("stage 4 trigger variable left: %s\n", name.c_str()); ++own; }
        CHECK(own == 0);
        CHECK(sim.world().has<taiga::stage4::Skills>(taiga::findBear(game, sim)) && sim.world().has<taiga::stage4::CampEffect>(taiga::findBear(game, sim)));
    }
    CHECK(book["book"].integer() == 1 && book["tripsKey"].integer() == 1 && book["goals"].size() == 4 && book["skills"].size() == 5);
    CHECK(book["guide"]["title"].str() == "По следу");

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("stage 4 match test passed\n");
    return 0;
}
