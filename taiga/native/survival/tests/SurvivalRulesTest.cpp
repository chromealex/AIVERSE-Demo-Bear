// Unit checks of SurvivalRules.h / TaigaWater.h against the numbers of the three.js game. Engine-free:
//   c++ -std=c++20 -I<engine> -I<engine>/libraries/include taiga/native/survival/tests/SurvivalRulesTest.cpp && ./a.out
#include "../SurvivalRules.h"
#include "../TaigaWater.h"
#include <cmath>
#include <cstdio>

using namespace taiga::survival;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

struct Slope final : DenTerrain {   // a dry slope rising to the north (-z), one tree, river far to the east
    i64 heightMm(i64, i64 z) const override { return -z * 180 / 1000; }
    i64 bankMm(i64 x, i64) const override { return 40000 - x; }
    bool blocked(i64 x, i64 z, i64 r) const override { return hypotMm(x - 6000, z + 1000) < r + 300; }
    bool roots(i64 x, i64 z, i64 r) const override { return hypotMm(x - 6000, z + 1000) < r; }
};

int main() {
    // helpers
    for (int d = 0; d < 360; d += 7) {
        const double a = d * 3.14159265 / 180;
        CHECK(std::abs(sinMilli(i64(a * 1000)) - std::lround(std::sin(a) * 1000)) <= 3);
        CHECK(std::abs(cosMilli(i64(a * 1000)) - std::lround(std::cos(a) * 1000)) <= 3);
    }
    CHECK(smoothMilli(0, 10, 5) == 500 && smoothMilli(0, 10, -1) == 0 && smoothMilli(0, 10, 99) == 1000);
    CHECK(hypotMm(3000, 4000) == 5000);
    CHECK(directionIndex(1000, 0) == 0 && directionIndex(0, -1000) == 8 && directionIndex(-1000, 0) == 16);

    // calendar: autumn lasts 240 units * 3 s = 720 s
    YearSettings ys;
    YearState y;
    CHECK(remainingSeconds(y, ys) == 720);
    y.seasonTicks = 360 * 20;
    CHECK(remainingSeconds(y, ys) == 360);
    CHECK(elapsedMilliUnits(y, ys) == 120000);
    // first autumn: pure autumn weights until the snow lead (last 60 units)
    auto c = climate(y, ys);
    CHECK(c.weights[kAutumn] == 1000 && c.ice == 0 && c.snow == 0);
    y.seasonTicks = 239 * 60;   // 1 unit before winter: cold = 59 units
    c = climate(y, ys);
    CHECK(c.ice > 300 && c.weights[kWinter] > 500 && c.snowpack > 0);
    YearState w{kWinter, 100 * 60, 0, 0, true};
    c = climate(w, ys);
    CHECK(c.ice == 1000 && c.weights[kWinter] == 1000 && c.snowpack == 1000);
    YearState sp{kSpring, 0, 1, 0, true};
    CHECK(climate(sp, ys).ice == 600);

    // satiety: summer drain .164 %/s idle, +.053 walking; winter .39
    auto cfg = bearSurvivalConfig(false);
    mech::SurvivalState body;
    CHECK(mech::survivalAddBody(cfg, body, kBearBody));
    body.bodies[kBearBody].hunger = kStartFood;
    mech::SurvivalInput in;
    in.bodies[kBearBody].exertionMilli = bearExertion(cfg, 1000, 0);
    for (int s = 1; s <= 100; ++s) CHECK(mech::stepSurvival(cfg, body, s, in).has_value());
    const i64 walked = kStartFood - body.bodies[kBearBody].hunger;
    CHECK(std::abs(walked - 21700) <= 200);   // 100 s * .217 %
    auto wc = bearSurvivalConfig(true);
    CHECK(wc.hungerPerTick == 390);

    // den site on a slope rising north: the entrance faces uphill, under the tree roots if reachable
    Slope slope;
    auto site = findDenSite(slope, 0, 0, 0);
    CHECK(site.has_value());
    if (site) {
        CHECK(site->z < 0);   // uphill
        CHECK(slope.bankMm(site->grassX, site->grassZ) >= 1300);
    }
    // too close to water: no site
    struct Wet final : DenTerrain {
        i64 heightMm(i64, i64) const override { return 0; }
        i64 bankMm(i64, i64) const override { return 1000; }
        bool blocked(i64, i64, i64) const override { return false; }
        bool roots(i64, i64, i64) const override { return false; }
    } wet;
    CHECK(!findDenSite(wet, 0, 0, 0));

    // salmon swipe and ice
    CHECK(inSwipe(0, 0, 1000, 0, 1200, 300, 0));
    CHECK(!inSwipe(0, 0, 1000, 0, 2500, 0, 0));
    CHECK(!inSwipe(0, 0, 1000, 0, -900, 0, 0));
    CHECK(!inSwipe(0, 0, 1000, 0, 1000, 900, 0) && inSwipe(0, 0, 1000, 0, 1000, 900, 5));
    CHECK(iceMilli(0, -2000, 500) == 0 && iceMilli(1000, -2000, 500) == 1000 && iceMilli(1000, 2000, 500) == 0);
    CHECK(freezePointMilli(0, 0) == 195 && freezePointMilli(9000, 0) == 705);
    mech::EcologyResourceState fish;
    CHECK(mech::ecologyAddResource(fish, fishNode(1, 20)));
    mech::EcologyResourceInput harvest; harvest.harvests.push_back({1, 1, 1});
    CHECK(mech::stepEcologyResources(fish, 1, harvest));
    CHECK(mech::ecologyResourceAmount(fish, 1) == 0);
    for (int t = 2; t <= 340; ++t) CHECK(mech::stepEcologyResources(fish, t, {}));
    CHECK(mech::ecologyResourceAmount(fish, 1) == 0);
    CHECK(mech::stepEcologyResources(fish, 341, {}));
    CHECK(mech::ecologyResourceAmount(fish, 1) == 1);

    // water: a 2-cell-wide stream across a 6x4 map
    taiga::TaigaWater water({"..==..", "..==..", "..==..", "..==.."}, -3000, 0);
    CHECK(water.wet(-500, 1500) && !water.wet(-1500, 1500));
    CHECK(water.bankMm(-500, 1500) == -500);
    CHECK(water.bankMm(-1500, 1500) == 500 && water.bankMm(-2500, 1500) == 1500);

    std::printf(failures ? "%d failures\n" : "all survival rules checks passed\n", failures);
    return failures ? 1 : 0;
}
