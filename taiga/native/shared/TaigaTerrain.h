// Pure formulas of docs/world.js that stage 4 needs (hash, the seeded random, value noise, river and lake centres,
// meadows), on the simulation scalar. hash and Random are bit-exact ports of the original integer code; the rest
// follows the original to Q16 precision. Water and shore distances are NOT computed here: the shore of the
// simulation is taiga_survival's TaigaWater (baked from the same map), passed in as `bank`.
#pragma once
#include "TaigaMath.h"
#include <cstdint>

namespace taiga::terrain {

using aiverse::Real;
using aiverse::operator""_fx;
using m::P;

// world.js hash(i, j, s): Math.imul mixing, unsigned 32-bit result.
inline uint32_t hash(int64_t i, int64_t j, int64_t s = 0) {
    auto imul = [](uint32_t a, uint32_t b) { return uint32_t(a * b); };
    uint32_t h = imul(uint32_t(int32_t(i)), 0x1f1f1f1fu) ^ imul(uint32_t(int32_t(j)), 0x6593a3b5u) ^ uint32_t(int32_t(s));
    h = imul(h ^ (h >> 16), 0x7feb352du);
    h = imul(h ^ (h >> 15), 0x846ca68bu);
    return h ^ (h >> 16);
}

// world.js randomSeed(seed): the LCG, values in [0, 1).
struct Random {
    uint32_t seed;
    explicit Random(uint32_t s) : seed(s) {}
    uint32_t nextBits() { seed = seed * 1664525u + 1013904223u; return seed; }
    Real next() { return Real::fromRatio(int64_t(nextBits()), int64_t(1) << 32); }
};

// world.js noise(x, z, seed): value noise in [-1, 1).
inline Real noise(Real x, Real z, int64_t seed) {
    const int64_t i = m::floor(x), j = m::floor(z);
    const Real a = m::smooth(Real{}, 1_fx, x - m::num(i)), b = m::smooth(Real{}, 1_fx, z - m::num(j));
    auto h = [&](int64_t u, int64_t v) { return Real::fromRatio(int64_t(hash(u, v, seed)), int64_t(1) << 31); };
    return m::mix(m::mix(h(i, j), h(i + 1, j), a), m::mix(h(i, j + 1), h(i + 1, j + 1), a), b) - 1_fx;
}

inline Real riverX(int64_t i, Real z) {
    return m::num(28 + 108 * i) + m::k(4.9) * m::sinr(z * m::k(.087)) + m::k(2.5) * m::sinr(z * m::k(.177)) +
           m::num(11) * noise(m::k(3.1) * m::num(i), z * m::k(.021), 8729);
}
inline int64_t riverIndex(Real x, Real z) {
    return m::round((x - m::num(28) - m::k(4.9) * m::sinr(z * m::k(.087)) - m::k(2.5) * m::sinr(z * m::k(.177))) / m::num(108));
}
// Salmon pool below the waterfall of river i, reach j (world.js pool).
inline P pool(int64_t i, int64_t j) {
    const Real z = m::num(j * 82 + 4);
    return {riverX(i, z) + m::k(2.1), z};
}
// Lake centre (world.js pond).
inline P pond(int64_t i, int64_t j) {
    return {m::num(68 + i * 108) + m::num(5) * m::sinr(m::num(j * 11)), m::num(26 + j * 82) + m::num(4) * m::sinr(m::num(5 * i))};
}
// world.js meadow(x, z); `bank` is the shore distance at (x, z) (negative in water).
inline Real meadow(Real x, Real z, Real bank) {
    const Real first = 1_fx - m::smooth(5_fx, 13_fx, m::hypot(x - 20_fx, (z - 1_fx) * m::k(.84)));
    const Real clearing = m::smooth(m::k(.04), m::k(.64), noise(x * m::k(.038), z * m::k(.038), 623) + m::k(.31) * noise(x * m::k(.11), z * m::k(.11), 351));
    return m::max(m::max(first, clearing * m::smooth(8_fx, 21_fx, m::hypot(x, z))), 1_fx - m::smooth(2_fx, 9_fx, bank));
}

}  // namespace taiga::terrain
