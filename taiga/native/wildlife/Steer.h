// Shared movement of the Тайга animals (stage 3): the kinematic walk of dynasty.js move() in fixed point.
// Positions are map metres on the XZ plane (V2 {x, z}), yaw in turns with the engine convention: yaw 0 faces +Z,
// forward = (sin yaw, cos yaw). Nothing here touches GameCore: the owner supplies the ground through `Ground`, so the
// same code runs in the native modules and in the unit tests.
#pragma once
#include "engine/core/Fixed.h"
#include "engine/core/FixedMath.h"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace taiga::steer {

using aiverse::Fixed;
using V2 = aiverse::BasicVec2<Fixed>;

constexpr Fixed fx(int64_t num, int64_t den = 1) { return Fixed::fromRatio(num, den); }
inline const Fixed kZero{};
inline const Fixed kOne = Fixed::fromInt(1);

inline Fixed length(V2 v) { return aiverse::fxSqrt(v.lengthSq()); }
inline Fixed dist(V2 a, V2 b) { return length(a - b); }
inline V2 forward(Fixed yaw) { return {aiverse::fxSinTurns(yaw), aiverse::fxCosTurns(yaw)}; }
inline V2 right(Fixed yaw) { return {aiverse::fxCosTurns(yaw), -aiverse::fxSinTurns(yaw)}; }
// Yaw that faces from a to b (turns, (-0.5, 0.5]).
inline Fixed towards(V2 a, V2 b) { const V2 d = b - a; return aiverse::fxAtan2Turns(d.x, d.y); }
// Shortest signed turn from a to b, in [-0.5, 0.5).
inline Fixed turn(Fixed a, Fixed b) {
    int64_t r = (b - a).raw % Fixed::kOne;
    if (r >= Fixed::kOne / 2) r -= Fixed::kOne;
    if (r < -Fixed::kOne / 2) r += Fixed::kOne;
    return Fixed::fromRaw(r);
}
inline Fixed wrap(Fixed yaw) { int64_t r = yaw.raw % Fixed::kOne; if (r < 0) r += Fixed::kOne; return Fixed::fromRaw(r); }
// 1 - exp(-k dt), as k dt / (1 + k dt): monotonic, exact at 0, the same frame-rate independence for small steps.
inline Fixed blend(Fixed k, Fixed dt) { const Fixed x = k * dt; return x / (kOne + x); }
inline Fixed damp(Fixed a, Fixed b, Fixed k, Fixed dt) { return a + (b - a) * blend(k, dt); }
inline Fixed smooth(Fixed e0, Fixed e1, Fixed x) {
    const Fixed t = aiverse::fxClamp((x - e0) / (e1 - e0), kZero, kOne);
    return t * t * (fx(3) - t * 2);
}
inline Fixed cosTurns(Fixed t) { return aiverse::fxCosTurns(t); }
inline Fixed sinTurns(Fixed t) { return aiverse::fxSinTurns(t); }
inline Fixed rad(int64_t milli) { return Fixed::fromRatio(milli * 1000, 6283185); }   // milliradians -> turns

struct Circle { V2 p{}; Fixed r{}; bool low = false; Fixed width{}; bool tree = false; };   // low: logs and stumps, animals step over them; tree: a standing trunk of that width

class Ground {
public:
    virtual ~Ground() = default;
    virtual Fixed height(V2 p) const = 0;          // ground under p
    virtual bool wet(V2 p) const = 0;              // river or lake cell (dynasty.js bankDistance < .5)
    virtual void near(V2 p, std::vector<Circle>& out) const = 0;   // trunks and rocks within ~3 m
};
inline Fixed clearance(const Circle& c, V2 p) { return dist(c.p, p) - c.r; }

struct Body {
    V2 p{};
    Fixed y{}, yaw{}, phase{}, gait{}, run{}, size = kOne;
    bool swim = false;
};

// dynasty.js move(): walk toward `aim` at most at `pace` m/s, braking inside `stop`, choosing the best of a fan of
// short steps around trunks (keeps a side until clear), turning smoothly. Returns the distance moved.
inline Fixed move(const Ground& ground, Body& a, V2 aim, Fixed pace, Fixed dt, Fixed stop = fx(24, 100), Fixed braking = fx(5, 2)) {
    const Fixed gap = dist(a.p, aim);
    const Fixed heading = towards(a.p, aim);
    const Fixed speed = aiverse::fxMin(pace, aiverse::fxMax(kZero, gap - stop) * braking);
    Fixed theta = heading;
    if (speed > fx(5, 100)) {
        thread_local std::vector<Circle> near;
        near.clear();
        ground.near(a.p, near);
        static const int64_t arcs[] = {0, 500, -500, 1000, -1000, 1550, -1550, 2100, -2100};   // milliradians
        Fixed best = Fixed::fromInt(-1000000);
        const Fixed reach = aiverse::fxMin(fx(87, 100), gap), room = a.size * fx(35, 100);
        for (const int64_t m : arcs) {
            const Fixed arc = rad(m), ang = heading + arc;
            const V2 q = a.p + forward(ang) * reach;
            Fixed score = cosTurns(arc) - fx(12, 100) * aiverse::fxAbs(turn(a.yaw, ang)) * fx(6283185, 1000000);
            for (const auto& o : near) {
                if (o.low) continue;
                const Fixed c = clearance(o, q);
                if (c < room) score -= (room - c) * 4;
            }
            if (score > best) { best = score; theta = ang; }
        }
    }
    if (gap > stop + fx(7, 100)) a.yaw = wrap(a.yaw + turn(a.yaw, theta) * blend(fx(8), dt));
    const Fixed step = speed * dt;
    a.p += forward(theta) * step;
    a.phase += step / (a.size * (speed > fx(26, 10) ? fx(216, 100) : fx(128, 100)));
    a.gait = damp(a.gait, smooth(fx(6, 100), fx(68, 100), speed), fx(10), dt);
    a.run = damp(a.run, smooth(fx(17, 10), fx(38, 10), speed), fx(8), dt);
    a.y = ground.height(a.p);
    a.swim = ground.wet(a.p);
    return step;
}

// dynasty.js clearing(): a dry spot with no trunk within 0.89 m on a spiral around pt (pt itself if none is found).
inline V2 clearing(const Ground& ground, V2 pt, Fixed angle, Fixed r) {
    std::vector<Circle> near;
    for (int i = 0; i < 32; ++i) {
        const Fixed t = angle + rad(2400) * i;
        const V2 q = pt + forward(t) * r;
        if (ground.wet(q)) continue;
        near.clear();
        ground.near(q, near);
        bool clear = true;
        for (const auto& o : near) if (clearance(o, q) <= fx(89, 100)) { clear = false; break; }
        if (clear) return q;
    }
    return pt;
}

// Straight line from a to b crosses no trunk (bites and swats never go through a wall).
inline bool lineClear(const Ground& ground, V2 a, V2 b, Fixed margin, int samples) {
    std::vector<Circle> near;
    ground.near(a, near);
    for (int i = 1; i <= samples; ++i) {
        const V2 q = a + (b - a) * Fixed::fromRatio(i, samples + 1);
        for (const auto& o : near) if (!o.low && clearance(o, q) < margin) return false;
    }
    return true;
}

// Deterministic 32-bit hash (world.js hash() role): seeds, draws and placement.
inline uint32_t hash(uint64_t a, uint64_t b, uint64_t c) {
    uint64_t h = 0x9e3779b97f4a7c15ull ^ (a * 0xbf58476d1ce4e5b9ull);
    h ^= b + 0x94d049bb133111ebull + (h << 6) + (h >> 2);
    h ^= c + 0x2545f4914f6cdd1dull + (h << 6) + (h >> 2);
    h ^= h >> 31; h *= 0x7fb5d329728ea185ull; h ^= h >> 27;
    return uint32_t(h);
}
inline Fixed unit(uint32_t h) { return Fixed::fromRaw(int64_t(h >> 16)); }   // [0, 1)

}  // namespace taiga::steer
