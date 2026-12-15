// den.js on stage 1's world (taiga::geo::World, world metres, doubles like the JS): spot() picks the den site,
// forage() the dry grass, approach() / denPath() the scripted walk that lines the paws up with the cut.
// Ported line by line; the comments name the JS.
#pragma once
#include "../core/World.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace taiga::den {

namespace geo = taiga::geo;
inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kReach = 6.6;   // denReach

inline double gap(double a, double b) { return std::atan2(std::sin(a - b), std::cos(a - b)); }
inline double mix(double a, double b, double t) { return a + (b - a) * t; }
inline double smooth(double a, double b, double x) { const double t = std::clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3 - 2 * t); }

struct Pose { double x = 0, z = 0, y = 0, yaw = 0; };
// one leg of the scripted walk: from (x, z, yaw) to (endX, endZ, yaw + angle) in `duration` seconds
struct Leg { double x = 0, z = 0, endX = 0, endZ = 0, yaw = 0, angle = 0, duration = 0; };
struct Path { Leg first; bool hasNext = false; Leg next; };
struct Site { double x = 0, y = 0, z = 0, workX = 0, workZ = 0, dx = 1, dz = 0, yaw = 0; bool roots = false; double grassX = 0, grassZ = 0; };

// approach(world, p, target, site, entrance): `faceYaw` = site ? site.yaw : null; `entrance`: the den's own
// mound may be brushed at its lip (> 1.75 m from its centre) and the path must stay on dry ground
inline std::optional<Leg> approach(geo::World& world, const Pose& p, double tx, double tz, const double* faceYaw, bool entrance) {
    const double start = p.yaw, yaw = faceYaw ? *faceYaw : std::atan2(p.z - tz, tx - p.x);
    // Walk the last short distance to line up the digging paws with the cut.
    const double ex = faceYaw ? tx : tx - std::cos(yaw) * 1.02, ez = faceYaw ? tz : tz + std::sin(yaw) * 1.02;
    const double length = std::hypot(ex - p.x, ez - p.z), angle = gap(yaw, start);
    const int steps = std::max(12, int(std::ceil(length / .16)));
    for (int i = 0; i <= steps; i++) {
        const double t = double(i) / steps, u = mix(p.x, ex, t), v = mix(p.z, ez, t), a = start + angle * t;
        if (entrance && geo::bankDistance(u, v) < .2) return std::nullopt;
        for (const geo::Block* o : world.near(u, v)) {
            // A marked den has an invisible collision circle before the first scoop.
            // Allow the bear to turn at its lip, never to walk through the mound.
            if (entrance && o->kind == geo::Kind::Den && std::hypot(u - o->x, v - o->z) > 1.75) continue;
            for (const auto& s : geo::kShape)
                if (geo::distance(*o, u + s[0] * std::cos(a), v - s[0] * std::sin(a)) < s[1] - .005) return std::nullopt;
        }
    }
    return Leg{p.x, p.z, ex, ez, start, angle, std::max({.27, std::abs(angle) * .39, length / .93})};
}

// If turning and walking at once brushes a tree, back into the open
// space in front of the entrance first, then turn to face the cut.
inline std::optional<Path> denPath(geo::World& world, const Pose& p, const Site& site) {
    if (auto direct = approach(world, p, site.workX, site.workZ, &site.yaw, true)) return Path{*direct, false, {}};
    for (double back : {0.0, .9, 1.65})
        for (double side : {0.0, .85, -.85}) {
            const double mx = site.workX - site.dx * back - site.dz * side, mz = site.workZ - site.dz * back + site.dx * side;
            for (double angle : {p.yaw, site.yaw, std::atan2(p.z - mz, mx - p.x)}) {
                const auto first = approach(world, p, mx, mz, &angle, true);
                if (!first) continue;
                const auto last = approach(world, Pose{mx, mz, p.y, angle}, site.workX, site.workZ, &site.yaw, true);
                if (last) return Path{*first, true, *last};
            }
        }
    return std::nullopt;
}

inline std::optional<std::pair<double, double>> forage(geo::World& world, const Site& site) {
    // Find reachable dry litter, with no climb or stream crossing on the return leg.
    for (double d : {5.4, 4.2, 3.3, 2.7})
        for (int i = 0; i < 19; i++) {
            const double a = site.yaw + kPi + (i % 2 ? 1 : -1) * std::ceil(i / 2.0) * .195;
            const double dx = std::cos(a), dz = -std::sin(a);
            bool clear = true;
            for (double l = .3; l <= d + .35; l += .32) {
                const double x = site.workX + dx * l, z = site.workZ + dz * l;
                bool hit = geo::bankDistance(x, z) < 1.3;
                if (!hit) for (const geo::Block* o : world.near(x, z)) if (geo::distance(*o, x, z) < .97) { hit = true; break; }
                if (hit) { clear = false; break; }
            }
            if (clear) return std::pair{site.workX + dx * d, site.workZ + dz * d};
        }
    return std::nullopt;
}

inline std::optional<Site> spot(geo::World& world, const Pose& p, bool locked = false) {
    if (geo::bankDistance(p.x, p.z) < 2.4) return std::nullopt;
    const std::vector<geo::Block*> nearby = world.near(p.x, p.z);   // a copy: later near() calls reuse the buffer
    std::optional<Site> best;
    double high = -1e300;
    // Look for a dry uphill bank, preferably beside mature roots. Keep a
    // body-width path open behind the entrance and a clear turning circle.
    for (int i = 0; i < (locked ? 1 : 32); i++) {
        const double yaw = p.yaw + i * kPi / 16, dx = std::cos(yaw), dz = -std::sin(yaw);
        const double x = p.x + dx * 2.52, z = p.z + dz * 2.52;
        const double y = world.ground(x, z), front = world.ground(p.x + dx, p.z + dz);
        if (geo::bankDistance(x, z) < 2.65 || y - front < -.065 || y - front > .59) continue;
        if (std::any_of(nearby.begin(), nearby.end(), [&](const geo::Block* o) {
                return geo::distance(*o, x, z) < 1.32 || geo::distance(*o, p.x + dx * 1.25, p.z + dz * 1.25) < .87; }))
            continue;
        const double tilt = std::abs(world.ground(x - dz, z + dx) - world.ground(x + dz, z - dx));
        if (tilt > .56 || std::abs(p.y - front) > .36) continue;
        const bool roots = std::any_of(nearby.begin(), nearby.end(), [&](const geo::Block* o) {
            return o->kind == geo::Kind::Tree && o->width > .21 && geo::distance(*o, x, z) < 2.16; });
        const double rise = world.ground(x + dx, z + dz) - front;
        if ((!roots && rise < .13) || rise < -.14 || rise > .96) continue;
        const double score = std::min(.55, rise) + .24 * double(roots) - .55 * tilt - .04 * std::abs(gap(yaw, p.yaw)) - .33 * std::max(0.0, std::cos(yaw));
        if (score <= high) continue;
        Site site{x, y, z, p.x, p.z, dx, dz, yaw, roots};
        const auto grass = forage(world, site);
        if (!grass || !approach(world, p, site.workX, site.workZ, &site.yaw, false)) continue;
        site.grassX = grass->first; site.grassZ = grass->second;
        high = score; best = site;
    }
    return best;
}

} // namespace taiga::den
