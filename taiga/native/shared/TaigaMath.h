// Small Real helpers shared by the stage 4 modules (construction, journeys, save). The original game works in
// radians and metres with doubles; these keep the same formulas on the simulation scalar (Fixed in deterministic
// builds). Constants are quantized from their decimal literal once (realFromDouble), never from runtime doubles.
#pragma once
#include "engine/core/Fixed.h"
#include "engine/core/FixedMath.h"
#include <cstdint>

namespace taiga::m {

using aiverse::Real;
using aiverse::operator""_fx;

inline Real k(double literal) { return aiverse::realFromDouble(literal); }
inline Real ratio(int64_t num, int64_t den) { return Real::fromRatio(num, den); }
inline Real num(int64_t v) { return Real::fromInt(v); }

// 1 / (2 pi): radians -> turns.
inline Real invTau() { static const Real v = k(0.15915494309189535); return v; }
inline Real tau() { static const Real v = k(6.283185307179586); return v; }
inline Real pi() { static const Real v = k(3.141592653589793); return v; }

inline Real sinr(Real radians) { return aiverse::fxSinTurns(radians * invTau()); }
inline Real cosr(Real radians) { return aiverse::fxCosTurns(radians * invTau()); }
inline Real atan2r(Real y, Real x) { return aiverse::fxAtan2Turns(y, x) * tau(); }

inline Real abs(Real a) { return aiverse::fxAbs(a); }
inline Real min(Real a, Real b) { return aiverse::fxMin(a, b); }
inline Real max(Real a, Real b) { return aiverse::fxMax(a, b); }
inline Real clamp(Real v, Real lo, Real hi) { return aiverse::fxClamp(v, lo, hi); }
inline Real sqrt(Real a) { return aiverse::fxSqrt(a); }
inline Real hypot(Real x, Real z) { return aiverse::fxSqrt(x * x + z * z); }
inline Real mix(Real a, Real b, Real t) { return a + (b - a) * t; }
// smoothstep of the original (world.js smooth): 0 below a, 1 above b.
inline Real smooth(Real a, Real b, Real t) {
    Real u = clamp((t - a) / (b - a), Real{}, 1_fx);
    return u * u * (3_fx - 2_fx * u);
}
// Math.round of the original (half up).
inline int64_t round(Real v) { return (v + ratio(1, 2)).floorInt(); }
inline int64_t floor(Real v) { return v.floorInt(); }

// The original's ground-plane point: x forward, z to the right, yaw in radians (world.js / building.js `point`).
struct P { Real x{}, z{}; };
inline Real range(P a, P b) { return hypot(a.x - b.x, a.z - b.z); }

// Yaw conventions. The original turns by `yaw` radians with forward (cos yaw, -sin yaw); the engine's Transform
// yaw is in turns with forward (sin yaw, cos yaw). engineYaw = yaw / 2pi + 1/4.
inline Real engineYawFromRadians(Real yaw) {
    Real t = yaw * invTau() + ratio(1, 4);
    return t - num(t.floorInt());
}
inline Real radiansFromEngineYaw(Real turns) { return (turns - ratio(1, 4)) * tau(); }

}  // namespace taiga::m
