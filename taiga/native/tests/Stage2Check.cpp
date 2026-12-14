// Headless smoke of stage 2 (taiga_survival) on the real project: the engine's Simulation + GameCore load
// taiga/game.json, rules.json and the map, then run the match and read the survival bus.
//   taiga_stage2_check <taiga project dir>
// Built only with -DTAIGA_STAGE2_CHECK=ON (see native/CMakeLists.txt); exit code 0 = every check passed.
#include "../survival/TaigaBus.h"
#include "engine/physis/Physis.h"
#include "engine/world/nereid/NereidMapWaterLevel.h"
#include "engine/data/JsonCompose.h"
#include "engine/game/GameCore.h"
#include "engine/game/Native.h"
#include "engine/game/Tiles.h"
#include "engine/game/Script.h"
#include "engine/sim/Simulation.h"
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
        size_t survival = 0;
        for (size_t i = 0; i < game->native().ids().size(); ++i) if (game->native().ids()[i] == "taiga_survival") survival = i;
        const int ticks = 20 * 780;
        for (int i = 0; i < ticks; ++i) {
            auto& v = sim->world().resource<NativeStore>()->modules[survival].values;
            v["started"] = 1; v["food"] = 90000;
            sim->step();
            if (i % 2000 == 0)
                std::printf("t=%d meal=%.3f cold=%.3f snow=%.3f surge=%.3f\n", i,
                            taiga::bus::get(*game, *sim, taiga::bus::kMeal).toDouble(),
                            taiga::bus::get(*game, *sim, taiga::bus::kCold).toDouble(),
                            taiga::bus::get(*game, *sim, taiga::bus::kSnow).toDouble(),
                            taiga::bus::get(*game, *sim, "taiga_surge").toDouble());
        }
        for (const auto& [name, value] : game->state(*sim).trig.vars) std::printf("  %s = %.3f\n", name.c_str(), value.toDouble());
        CHECK(sim->tick() >= uint64_t(ticks), "tick %llu", (unsigned long long)sim->tick());
        CHECK(taiga::bus::get(*game, *sim, taiga::bus::kCold).toDouble() > 0.1, "winter frost after the autumn");
        // snow and ice live in PHYSIS (written by taiga_survival), the surge is the NEREID map water rise
        CHECK(physis::externalSnowIce(sim->world()), "map physis.snowIce external");
        physis::Sample cell{};
        CHECK(physis::sample(sim->world(), 25, 25, cell), "PHYSIS grid over the map");
        const double snow = taiga::bus::get(*game, *sim, taiga::bus::kSnow).toDouble();
        const double cold = taiga::bus::get(*game, *sim, taiga::bus::kCold).toDouble();
        CHECK(std::abs(cell.surface.snowpack.toDouble() - snow) < 2e-3 && std::abs(cell.surface.ice.toDouble() - cold) < 2e-3,
              "PHYSIS snow %.3f ice %.3f vs bus %.3f %.3f", cell.surface.snowpack.toDouble(), cell.surface.ice.toDouble(), snow, cold);
        CHECK(std::abs(lib::nereid::mapWaterRise(sim->world()).toDouble() - taiga::bus::get(*game, *sim, "taiga_surge").toDouble()) < 2e-3,
              "NEREID rise follows the surge");

    } catch (const std::exception& e) {
        std::printf("EXCEPTION %s\n", e.what());
        return 1;
    }
    std::printf(failures ? "%d failures\n" : "stage 2 smoke passed\n", failures);
    return failures ? 1 : 0;
}
