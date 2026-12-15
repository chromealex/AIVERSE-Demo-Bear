// Тайга stage 2 rules: the year (seasons, snow and ice), satiety, hibernation, the den and salmon fishing.
// A port of docs/seasons.js, docs/den.js and the survival / salmon parts of docs/wildlife.js onto the engine's
// libraries: the season clock runs on world-calendar (Calendar.h), satiety is a survival-ecology body
// (Survival.h) and every salmon is a survival-ecology renewable node (EcologyResources.h).
//
// Pure, integer-only and engine-free apart from those library headers, so it is unit tested on its own
// (tests/SurvivalRulesTest.cpp); TaigaSurvival.cpp wires it to the GameCore world.
// Units: time in simulation ticks, distances and heights in millimetres, fractions in milli (0..1000),
// satiety as the survival meter (0..100000 = 0..100 %).
#pragma once
#include <aiverselib/mechanics/EcologyResources.h>
#include <aiverselib/mechanics/Survival.h>
#include <aiverselib/systems/Calendar.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace taiga::survival {

using i64 = std::int64_t;
namespace mech = aiverse::lib::mechanics;
namespace wcal = aiverse::lib::systems;

// ---------------------------------------------------------------- integer helpers
inline i64 smoothMilli(i64 a, i64 b, i64 x) {   // smoothstep(a, b, x) in milli
    if (b == a) return x < a ? 0 : 1000;
    const i64 t = std::clamp<i64>((x - a) * 1000 / (b - a), 0, 1000);
    return t * t * (3000 - 2 * t) / 1000000;
}
// sin of an angle in milliradians, in milli (Bhaskara I approximation, error < 0.2 %).
inline i64 sinMilli(i64 mrad) {
    constexpr i64 pi = 3142, tau = 6283;
    i64 x = ((mrad % tau) + tau) % tau;
    const i64 sign = x > pi ? -1 : 1;
    if (x > pi) x -= pi;
    const i64 p = x * (pi - x);   // x(pi - x), milli^2
    return sign * 16 * p * 1000 / (5 * pi * pi - 4 * p);
}
inline i64 cosMilli(i64 mrad) { return sinMilli(mrad + 1571); }
// x^0.69 for x in milli (snowpack curve of seasons.js), piecewise linear over tenths.
inline i64 pow069Milli(i64 x) {
    static constexpr std::array<i64, 11> t{0, 204, 329, 436, 531, 620, 703, 782, 857, 930, 1000};
    x = std::clamp<i64>(x, 0, 1000);
    const i64 i = std::min<i64>(x / 100, 9), f = x - i * 100;
    return t[size_t(i)] + (t[size_t(i + 1)] - t[size_t(i)]) * f / 100;
}
inline i64 hypotMm(i64 dx, i64 dz) {   // integer sqrt(dx^2 + dz^2)
    const unsigned long long s = (unsigned long long)(dx * dx + dz * dz);
    unsigned long long r = 0, bit = 1ull << 62;
    unsigned long long n = s;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; } else r >>= 1;
        bit >>= 2;
    }
    return i64(r);
}
// 32 compass directions in the convention of the JS game: angle a, step (cos a, -sin a). Index 0 = +x.
struct Dir { i64 dx, dz; };
inline Dir direction(int index) {
    const i64 a = i64(((index % 32) + 32) % 32) * 6283 / 32;
    return {cosMilli(a), -sinMilli(a)};
}
// Nearest of the 32 directions to a (non-zero) world vector.
inline int directionIndex(i64 dx, i64 dz) {
    int best = 0; i64 high = -(i64(1) << 62);
    for (int i = 0; i < 32; ++i) {
        const Dir d = direction(i);
        const i64 dot = dx * d.dx + dz * d.dz;
        if (dot > high) { high = dot; best = i; }
    }
    return best;
}
inline i64 seconds(i64 s10, i64 tickRate) { return s10 * tickRate / 10; }   // tenths of a second -> ticks

// ---------------------------------------------------------------- the year
enum Season : int { kAutumn = 0, kWinter = 1, kSpring = 2, kSummer = 3 };
inline constexpr std::array<const char*, 4> kSeasonNames{"Осень", "Зима", "Весна", "Лето"};
inline constexpr std::array<i64, 4> kSeasonUnits{240, 155, 190, 210};   // seasons.js duration, calendar units

struct YearSettings {
    i64 tickRate = 20;
    i64 secondsPerUnit = 3;   // seasons.js secondsPerTick: passive needs and the calendar share this pace
};
// One calendar unit of seasons.js is one world-calendar "day": the library turns ticks into units and fractions
// (minutes of 1440) exactly, so saves, pauses and replays read the same date.
inline wcal::CalendarConfig calendarConfig(const YearSettings& s) {
    wcal::CalendarConfig c;
    c.dayTicks = std::uint32_t(std::max<i64>(1, s.secondsPerUnit * s.tickRate));
    c.startMinute = 0; c.startWeekday = 0; c.workDays = 7;
    return c;
}

struct YearState {
    int index = kAutumn;     // cal.index
    i64 seasonTicks = 0;     // ticks the clock has run in this season
    i64 years = 0;           // cal.years
    i64 sleepTicks = 0;      // hibernation fade left (cal.sleep)
    bool home = false;       // a finished den exists (cal.home)
    bool operator==(const YearState&) const = default;
};
inline i64 seasonMinutes(const YearState& y, const YearSettings& s) {   // elapsed calendar minutes (1440 per unit)
    return wcal::calendarAbsoluteMinute(std::uint64_t(std::max<i64>(0, y.seasonTicks)), calendarConfig(s));
}
inline i64 elapsedMilliUnits(const YearState& y, const YearSettings& s) { return seasonMinutes(y, s) * 1000 / wcal::kMinutesPerDay; }
inline i64 lengthMilliUnits(int index) { return kSeasonUnits[size_t(index & 3)] * 1000; }
inline i64 remainingSeconds(const YearState& y, const YearSettings& s) {   // ceil, as the HUD shows it
    const i64 left = std::max<i64>(0, kSeasonUnits[size_t(y.index & 3)] * wcal::kMinutesPerDay - seasonMinutes(y, s));
    return (left * s.secondsPerUnit + wcal::kMinutesPerDay - 1) / wcal::kMinutesPerDay;
}

// seasons.js climate(): blend weights of the four seasons, falling snow, river ice and the snow cover.
struct Climate {
    std::array<i64, 4> weights{1000, 0, 0, 0};
    i64 snow = 0;       // falling snow density (frost.x)
    i64 ice = 0;        // cold driving the river ice (frost.y)
    i64 snowpack = 0;   // ground snow cover
    bool operator==(const Climate&) const = default;
};
inline Climate climate(const YearState& y, const YearSettings& s) {
    Climate c;
    const i64 length = lengthMilliUnits(y.index), t = std::min(elapsedMilliUnits(y, s), length);
    const i64 lead = std::min<i64>(60000, length * 32 / 100);
    const i64 fade = smoothMilli(0, 19000, t);
    c.weights = {0, 0, 0, 0};
    c.weights[size_t(y.index)] = fade;
    c.weights[size_t((y.index + 3) % 4)] = 1000 - fade;
    if (y.index == kAutumn && y.years == 0) c.weights = {1000, 0, 0, 0};
    if (y.index == kWinter || (y.index == kAutumn && t >= length - lead)) {
        const i64 cold = y.index == kAutumn ? 60 * (1000 - (length - t) * 1000 / lead) : 60000 + t;
        const i64 cover = smoothMilli(6000, 79000, cold);
        c.weights = {1000 - cover, cover, 0, 0};
        const i64 flutter = 770 + 170 * sinMilli(cold * 146 / 1000) / 1000 + 60 * cosMilli(cold * 370 / 1000) / 1000;
        c.snow = smoothMilli(0, 13000, cold) * (390 + 610 * smoothMilli(10000, 55000, cold) / 1000) / 1000 * flutter / 1000;
        if (y.index == kWinter) c.snow = c.snow * (1000 - smoothMilli(length - 19000, length, t)) / 1000;
        c.ice = smoothMilli(13000, 79000, cold);
        // Flowing channels start to open just before spring.
        if (y.index == kWinter) c.ice = c.ice * (1000 - 400 * smoothMilli(length - 13000, length, t) / 1000) / 1000;
    } else if (y.index == kSpring) {
        c.ice = 600 * (1000 - smoothMilli(0, 20000, t)) / 1000;
    }
    c.snowpack = pow069Milli(c.weights[kWinter]);
    return c;
}

// ---------------------------------------------------------------- satiety (survival-ecology body)
// stage 3's Nature.incident (events.js): the flood raises the river, the salmon run brings a shoal
inline constexpr int kIncidentFlood = 1, kIncidentSalmon = 4;
inline constexpr i64 kBearBody = 1;
inline constexpr i64 kStartFood = 54000;    // survival() food: 54 %
inline constexpr i64 kSleepCost = 18000;    // stats.sleepCost default: 18 %
inline constexpr i64 kSleepFloor = 12000;   // waking never leaves less than 12 %
inline constexpr i64 kSleepMargin = 6000;   // required = sleepCost + 6

// The JS drain per second: (winter ? .39 : .164) + .126 * run + .053 * gait, times `drain`. The body steps once a
// second, so the per-step rates are the per-second percentages in meter units. Temperature, thirst and stamina
// are switched off: the bear's coat makes cold irrelevant in the original and it has no water need.
inline mech::SurvivalConfig bearSurvivalConfig(bool winter, i64 drainMilli = 1000) {
    mech::SurvivalConfig c;
    c.hungerPerTick = std::max<i64>(1, (winter ? 390 : 164) * drainMilli / 1000);
    c.exertionHungerMilli = 2000;   // exertion 1000 adds 2x the base rate (see bearExertion)
    c.thirstPerTick = 0;
    c.staminaDrain = 0; c.staminaRegen = 0;
    c.comfortLowMilli = -150000; c.comfortHighMilli = 150000;   // no exposure
    c.starveDamage = 0; c.thirstDamage = 0; c.coldDamage = 0; c.heatDamage = 0;
    return c;
}
// Exertion that makes the library add exactly the JS movement drain (gait .053, run .126 per second, x drain).
inline i64 bearExertion(const mech::SurvivalConfig& c, i64 gaitMilli, i64 runMilli, i64 drainMilli = 1000, i64 staminaSkill = 0) {
    const i64 extra = (53 * gaitMilli + 126 * runMilli * (1000 - 80 * staminaSkill) / 1000) / 1000 * drainMilli / 1000;   // meter / s
    return std::clamp<i64>(extra * 1000000 / (c.hungerPerTick * c.exertionHungerMilli), 0, 1000);
}

// ---------------------------------------------------------------- the den
enum class DenStage : int { Find = 0, Dig = 1, Gather = 2, Line = 3, Home = 4 };
inline constexpr i64 kDenReachMm = 6600;     // den.js denReach: digging can start from 6.6 m
inline constexpr i64 kGrassReachMm = 2150;
inline constexpr i64 kHomeReachMm = 1950;
inline constexpr i64 kArriveMm = 1000;       // work starts when the bear stands this close to the work point
inline constexpr i64 kWanderMm = 450;        // moving this far from the work point while working stops the job

struct DenSite {
    i64 x = 0, z = 0, y = 0;        // the burrow (world mm)
    i64 workX = 0, workZ = 0;       // where the bear stands to dig and line it
    i64 grassX = 0, grassZ = 0;     // dry litter for the bedding
    int dir = 0;                    // direction index of the entrance (bear -> burrow)
    bool roots = false;             // under the roots of a mature tree
    bool operator==(const DenSite&) const = default;
};

// What site search needs from the world (heights in mm; TaigaSurvival.cpp answers from GameCore and the map).
struct DenTerrain {
    virtual ~DenTerrain() = default;
    virtual i64 heightMm(i64 x, i64 z) const = 0;
    virtual i64 bankMm(i64 x, i64 z) const = 0;                       // TaigaWater sign convention
    virtual bool blocked(i64 x, i64 z, i64 radiusMm) const = 0;       // a tree, rock or log within radius
    virtual bool roots(i64 x, i64 z, i64 radiusMm) const = 0;         // a mature tree within radius
};

// den.js forage(): reachable dry litter behind the entrance with no stream on the way back.
inline std::optional<std::pair<i64, i64>> forage(const DenTerrain& w, const DenSite& s) {
    for (i64 d : {5400, 4200, 3300, 2700})
        for (int i = 0; i < 19; ++i) {
            const int off = (i % 2 ? 1 : -1) * ((i + 1) / 2);
            const Dir a = direction(s.dir + 16 + off);
            bool clear = true;
            for (i64 l = 300; l <= d + 350 && clear; l += 320) {
                const i64 x = s.workX + a.dx * l / 1000, z = s.workZ + a.dz * l / 1000;
                if (w.bankMm(x, z) < 1300 || w.blocked(x, z, 970)) clear = false;
            }
            if (clear) return std::pair{s.workX + a.dx * d / 1000, s.workZ + a.dz * d / 1000};
        }
    return std::nullopt;
}

// den.js spot(): a dry uphill bank in front of the bear, preferably under mature roots, with a clear entrance.
// facing: the bear's direction index. Returns the best site or nothing.
inline std::optional<DenSite> findDenSite(const DenTerrain& w, i64 px, i64 pz, int facing) {
    if (w.bankMm(px, pz) < 2400) return std::nullopt;
    const i64 py = w.heightMm(px, pz);
    std::optional<DenSite> best;
    i64 high = -(i64(1) << 62);
    for (int i = 0; i < 32; ++i) {
        const int index = facing + i;
        const Dir d = direction(index);
        const i64 x = px + d.dx * 2520 / 1000, z = pz + d.dz * 2520 / 1000;
        const i64 y = w.heightMm(x, z), front = w.heightMm(px + d.dx, pz + d.dz);
        if (w.bankMm(x, z) < 2650 || y - front < -65 || y - front > 590) continue;
        if (w.blocked(x, z, 1320) || w.blocked(px + d.dx * 1250 / 1000, pz + d.dz * 1250 / 1000, 870)) continue;
        const i64 tilt = std::abs(w.heightMm(x - d.dz, z + d.dx) - w.heightMm(x + d.dz, z - d.dx));
        if (tilt > 560 || std::abs(py - front) > 360) continue;
        const bool roots = w.roots(x, z, 2160);
        const i64 rise = w.heightMm(x + d.dx, z + d.dz) - front;
        if ((!roots && rise < 130) || rise < -140 || rise > 960) continue;
        const int turn = std::min(i, 32 - i);   // gap(yaw, p.yaw) in steps of pi/16
        const i64 score = std::min<i64>(550, rise) + (roots ? 240 : 0) - 550 * tilt / 1000 - 40 * turn * 196 / 1000
                          - 330 * std::max<i64>(0, d.dx) / 1000;
        if (score <= high) continue;
        DenSite s{x, z, y, px, pz, 0, 0, index & 31, roots};
        const auto grass = forage(w, s);
        if (!grass) continue;
        s.grassX = grass->first; s.grassZ = grass->second;
        high = score; best = s;
    }
    return best;
}

// ---------------------------------------------------------------- salmon
inline constexpr i64 kFishReachMm = 1830;    // catchAt: front 0.19..1.83 m, |side| <= .76 m (x skill)
inline constexpr i64 kFishFood = 26000, kSalmonRunFood = 34000;
inline constexpr i64 kFishCooldownS10 = 170;   // a caught salmon comes back after 17 s
inline constexpr i64 kMealS10 = 11;            // state.meal = 1.08 s between meals
inline constexpr i64 kFullMilli = 85000;       // above 85 % the bear ignores prey it has already caught once

struct FishSpot { i64 x = 0, z = 0; i64 freezeMilli = 1000; bool operator==(const FishSpot&) const = default; };

// world.js ice(): the shore freezes first, the deep middle of a channel last. depthMm = -bankMm inside water.
inline i64 freezePointMilli(i64 depthMm, i64 grainMilli) {
    return 195 + 510 * smoothMilli(0, 4350, depthMm) / 1000 + grainMilli;
}
inline i64 iceMilli(i64 coldMilli, i64 bankMm, i64 freezeMilli) {
    if (coldMilli <= 0 || bankMm > 680) return 0;
    return smoothMilli(freezeMilli - 59, freezeMilli + 59, coldMilli);
}
inline bool fishVisible(i64 iceAtFish) { return iceAtFish < 140; }

// Each salmon is a renewable node of one fish: caught -> depleted -> back after the cooldown.
inline mech::EcologyResourceNode fishNode(i64 id, i64 tickRate) {
    mech::EcologyResourceNode n;
    n.id = id; n.resource = 1; n.region = 0; n.amount = 1; n.capacity = 1;
    n.regrowPerPeriod = 1; n.periodTicks = 1; n.regrowDelayTicks = seconds(kFishCooldownS10, tickRate);
    return n;
}

// catchAt(): the salmon must be ahead of the moving bear, inside its swipe, and the bear at the water's edge.
// (dirX, dirZ): the bear's heading (any length > 0). huntingSkill widens the swipe by 6 % per level.
inline bool inSwipe(i64 bearX, i64 bearZ, i64 dirX, i64 dirZ, i64 fishX, i64 fishZ, i64 huntingSkill = 0) {
    const i64 len = hypotMm(dirX, dirZ);
    if (len <= 0) return false;
    const i64 dx = fishX - bearX, dz = fishZ - bearZ;
    const i64 front = (dx * dirX + dz * dirZ) / len, side = std::abs(dx * dirZ - dz * dirX) / len;
    return front >= 190 && front <= kFishReachMm && side <= 760 * (1000 + 60 * huntingSkill) / 1000;
}

}  // namespace taiga::survival
