// Headless smoke of stage 2 (taiga_survival) on the real project: the engine's Simulation + GameCore load
// taiga/game.json, rules.json and the map, then run the match and read the survival bus.
//   taiga_stage2_check <taiga project dir>
// Built only with -DTAIGA_STAGE2_CHECK=ON (see native/CMakeLists.txt); exit code 0 = every check passed.
#include "../family/Components.h"
#include "../survival/Components.h"
#include "../core/Components.h"
#include "../core/TaigaWorld.h"
#include "engine/physis/Physis.h"
#include "engine/world/nereid/NereidMapWaterLevel.h"
#include "engine/data/JsonCompose.h"
#include "engine/game/ColliderShape.h"
#include "engine/game/GameCore.h"
#include "engine/game/Native.h"
#include "engine/game/Tiles.h"
#include "engine/game/Script.h"
#include "engine/sim/Simulation.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

using namespace aiverse;
using namespace aiverse::game;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d %s | ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: taiga_stage2_check <taiga dir>\n"); return 2; }
    const std::string project = argv[1];
    try {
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
        SimConfig cfg; cfg.seed = 7;
        auto sim = std::make_unique<Simulation>(cfg, std::make_unique<GameCore>());
        sim->setup(rules, map);
        auto* game = static_cast<GameCore*>(&sim->module());
        std::printf("setup ok, modules:");
        for (const auto& id : game->native().ids()) std::printf(" %s", id.c_str());
        std::printf("\n");
        // the calendar runs once the bear has moved: start it, keep the bear fed, run past the autumn (720 s)
        namespace sv = taiga::survival;
        auto& w = sim->world();
        const auto denOf = [&]() -> const sv::Den* {
            const sv::Den* den = nullptr;
            w.each<sv::Den>([&](Entity, sv::Den& d) { den = &d; });
            return den;
        };
        const auto bearOf = [&] { return taiga::findBear(*game, *sim); };
        // den: B at the start (taiga_key_build), else try spots east along the start row until one takes;
        // the scripted walk, then 7.2 s of digging moves the den to the grass stage
        {
            sim->step();   // taiga_core builds the terrain and gives the bear its controller
            CHECK(taiga::terrain(*sim) != nullptr, "stage 1 terrain");
            auto* motion = w.tryGet<taiga::BearMotion>(taiga::findBear(*game, *sim));
            CHECK(motion != nullptr, "bear controller");
            // move the bear through its Transform (taiga_core takes a moved position over)
            const auto moveBear = [&](double x, double z) {
                auto& t = w.get<Transform>(taiga::findBear(*game, *sim));
                t.pos.x = taiga::real(taiga::toMapX(x)); t.pos.z = taiga::real(taiga::toMapZ(z));
            };
            const auto stageOf = [&] { const auto* d = denOf(); return (long long)(d ? d->stage : 0); };
            for (int tries = 0; motion && tries < 40 && stageOf() == 0; ++tries) {
                if (tries) moveBear(motion->ctl.p.x + 3, motion->ctl.p.z);
                Command b; b.tick = uint32_t(sim->tick()); b.player = 1; b.type = 32770; b.param = 0;   // B (TaigaBuild)
                sim->submit(b);
                for (int k = 0; k < 6 && stageOf() == 0; ++k) sim->step();   // the command lands after the input delay
            }
            CHECK(stageOf() == 1, "a den site found (stage %lld)", (long long)stageOf());
            const auto* d = denOf();
            if (d) std::printf("den at %.2f %.2f, job %d\n", d->x / 1000.0, d->z / 1000.0, int(w.get<sv::DenJob>(bearOf()).state));
            double maxDig = 0;
            for (int i = 0; i < 20 * 12; ++i) {
                sim->step();
                maxDig = std::max(maxDig, w.get<sv::DenJob>(bearOf()).dig / 1000.0);
            }
            CHECK(stageOf() == 2, "dug in 12 s (stage %lld, dig %lld)", (long long)stageOf(),
                  (long long)(denOf() ? denOf()->dig : -1));
            CHECK(maxDig > .9, "dig pose published (max %.3f)", maxDig);
            bool collider = false;
            w.each<sv::Den>([&](Entity e, sv::Den&) { collider = w.has<ColliderShape>(e); });
            CHECK(collider, "den mound has its ColliderShape");
        }
        // salmon: shown (kUnitHidden cleared) near the bear on open water, hidden again beyond 31 m
        {
            auto* motion = w.tryGet<taiga::BearMotion>(taiga::findBear(*game, *sim));
            const auto moveBear = [&](double x, double z) {
                auto& t = w.get<Transform>(taiga::findBear(*game, *sim));
                t.pos.x = taiga::real(taiga::toMapX(x)); t.pos.z = taiga::real(taiga::toMapZ(z));
            };
            std::pair<long long, long long> anchor{0, 0};
            w.each<sv::Salmon>([&](Entity, sv::Salmon& s) { if (s.slot == 0) anchor = {s.anchorX, s.anchorZ}; });
            const auto shownNear = [&] {
                int shown = 0;
                w.each<sv::Salmon>([&](Entity e, sv::Salmon&) { if (const auto* u = w.tryGet<Unit>(e); u && !(u->flags & kUnitHidden)) ++shown; });
                return shown;
            };
            const double homeX = motion->ctl.p.x, homeZ = motion->ctl.p.z;
            moveBear(anchor.first / 1000.0 + 4, anchor.second / 1000.0);
            for (int i = 0; i < 25; ++i) sim->step();
            const int near = shownNear();
            std::printf("salmon shown at the pool %d (fish near %.0f)\n", near, double(w.get<sv::Trail>(bearOf()).fishNear));
            CHECK(near > 0, "salmon shown near the bear");
            moveBear(homeX, homeZ);
            for (int i = 0; i < 25; ++i) sim->step();
            CHECK(shownNear() < near, "salmon hidden away from the bear (%d)", shownNear());
        }
        // flood: stage 3's Nature incident drives the surge (events.js .42 m at full strength) into NEREID and WorldFrost
        {
            taiga::stage3::Nature n; n.incident = 1; n.elapsed = Real::fromInt(30); n.left = Real::fromInt(30);
            w.setResource<taiga::stage3::Nature>(n);
            sim->step();
            const double surge = w.resource<taiga::WorldFrost>()->surge;
            std::printf("flood surge %.3f m, NEREID rise %.3f\n", surge, lib::nereid::mapWaterRise(w).toDouble());
            CHECK(std::abs(surge - .42) < 1e-3, "flood surge from Nature (%.3f)", surge);
            CHECK(std::abs(lib::nereid::mapWaterRise(w).toDouble() - surge) < 2e-3, "NEREID rise follows the flood");
            w.setResource<taiga::stage3::Nature>(taiga::stage3::Nature{});
            sim->step();
        }
        const int ticks = 20 * 780;
        for (int i = 0; i < ticks; ++i) {
            const Entity bear = bearOf();
            if (auto* trail = w.tryGet<sv::Trail>(bear)) trail->started = true;
            if (auto* sat = w.tryGet<sv::Satiety>(bear)) sat->body.bodies.at(sv::kBearBody).hunger = 90000;
            sim->step();
            if (i % 2000 == 0)
                std::printf("t=%d meal=%.3f cold=%.3f snow=%.3f surge=%.3f\n", i,
                            w.has<taiga::BearHold>(bearOf()) ? w.get<taiga::BearHold>(bearOf()).meal : 0.0,
                            w.resource<sv::Year>()->cold / 1000.0, w.resource<sv::Year>()->snowpack / 1000.0,
                            w.resource<taiga::WorldFrost>()->surge);
            if (i % 2000 == 0) {
                int shown = 0;
                w.each<sv::Salmon>([&](Entity e, sv::Salmon&) { if (const auto* u = w.tryGet<Unit>(e); u && !(u->flags & kUnitHidden)) ++shown; });
                std::printf("  salmon shown %d, near %.0f\n", shown, double(w.get<sv::Trail>(bearOf()).fishNear));
            }
        }
        for (const auto& [name, value] : game->state(*sim).trig.vars) std::printf("  %s = %.3f\n", name.c_str(), value.toDouble());
        CHECK(sim->tick() >= uint64_t(ticks), "tick %llu", (unsigned long long)sim->tick());
        CHECK((w.resource<sv::Year>()->cold / 1000.0) > 0.1, "winter frost after the autumn");
        // snow and ice live in PHYSIS (written by taiga_survival), the surge is the NEREID map water rise
        CHECK(std::abs(w.resource<taiga::WorldFrost>()->cold - w.resource<sv::Year>()->cold / 1000.0) < 1e-9, "WorldFrost follows the year");
        CHECK(physis::externalSnowIce(sim->world()), "map physis.snowIce external");
        physis::Sample cell{};
        CHECK(physis::sample(sim->world(), 25, 25, cell), "PHYSIS grid over the map");
        const double snow = (w.resource<sv::Year>()->snowpack / 1000.0);
        const double cold = (w.resource<sv::Year>()->cold / 1000.0);
        CHECK(std::abs(cell.surface.snowpack.toDouble() - snow) < 2e-3 && std::abs(cell.surface.ice.toDouble() - cold) < 2e-3,
              "PHYSIS snow %.3f ice %.3f vs bus %.3f %.3f", cell.surface.snowpack.toDouble(), cell.surface.ice.toDouble(), snow, cold);
        CHECK(std::abs(lib::nereid::mapWaterRise(sim->world()).toDouble() - w.resource<taiga::WorldFrost>()->surge) < 2e-3,
              "NEREID rise follows the surge");
        // ECS state: the salmon are persistent entities with their ecology node, the module keeps no NativeState
        int salmon = 0, hidden = 0;
        w.each<sv::Salmon>([&](Entity e, sv::Salmon&) {
            ++salmon;
            CHECK(w.has<sv::mech::EcologyResourceNode>(e), "salmon without its ecology node");
            if (const auto* u = w.tryGet<Unit>(e); u && (u->flags & kUnitHidden)) ++hidden;
        });
        std::printf("salmon entities %d (hidden %d)\n", salmon, hidden);
        CHECK(salmon >= 29, "resident salmon are entities (%d)", salmon);
        for (size_t i = 0; i < game->native().ids().size(); ++i)
            if (game->native().ids()[i] == "taiga_survival") {
                const auto& st = w.resource<NativeStore>()->modules[i];
                CHECK(st.values.empty() && st.arrays.empty(), "taiga_survival keeps NativeState (%zu values)", st.values.size());
            }
        // save round trip: the registered components and resources come back with the same checksum
        const uint64_t before = sim->checksum();
        const std::string bytes = sim->serialize();
        auto copy = std::make_unique<Simulation>(cfg, std::make_unique<GameCore>());
        copy->setup(rules, map);
        std::string loadErr;
        CHECK(copy->deserialize(bytes, &loadErr), "load: %s", loadErr.c_str());
        CHECK(copy->checksum() == before, "checksum after load %llx vs %llx", (unsigned long long)copy->checksum(), (unsigned long long)before);
        const auto* y2 = copy->world().resource<sv::Year>();
        CHECK(y2 && y2->season == w.resource<sv::Year>()->season && y2->years == w.resource<sv::Year>()->years, "Year resource restored");

    } catch (const std::exception& e) {
        std::printf("EXCEPTION %s\n", e.what());
        return 1;
    }
    std::printf(failures ? "%d failures\n" : "stage 2 smoke passed\n", failures);
    return failures ? 1 : 0;
}
