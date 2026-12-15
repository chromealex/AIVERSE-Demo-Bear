// What the stage 4 modules read from the other stages, in one place: their public components (no trigger variables
// between modules). Stage 1: taiga::BearHold (hunting), taiga::WorldFrost (surge); stage 2 (survival/Components.h):
// Satiety, Trail, Hibernation, DenJob on the bear and the den entity's Den; stage 3 (family/Components.h): Hunter and
// Dynasty on the bear. Values in the units the stage 4 logic uses: world metres and radians, satiety in %.
#pragma once
#include "TaigaMath.h"
#include "../core/Components.h"
#include "../core/TaigaWorld.h"
#include "../family/Components.h"
#include "../survival/Components.h"
#include "engine/core/Fixed.h"
#include "engine/sim/Simulation.h"

namespace taiga::others {

using aiverse::Real;

struct Den {
    bool placed = false, ready = false, job = false;   // a den site exists, dug and lined (cal.home), den job running
    Real x{}, z{}, yaw{};                               // the burrow, world metres / radians
    int activity = 0;                                    // 0 none, 1 digging, 2 lining (camp.activity())
    Real progress{};                                     // of that activity 0..1
};

struct Facts {
    Real food{}, overflow{};                 // satiety % (JS state.food), cumulative overflow %
    int64_t fish = 0, game = 0, marks = 0;
    int64_t winters = 0;
    int alert = 0;
    bool sleeping = false, lost = false, started = false, hunting = false, paired = false, following = false;
    Real surge{};                            // flood surge of the water level, metres
    bool scent = false;                      // the strongest scent in reach (kind 1 hare, 2 deer, 3 salmon), map metres
    int scentKind = 0;
    Real scentX{}, scentZ{};
    Den den;
};

inline Facts read(aiverse::Simulation& sim, aiverse::Entity bear) {
    namespace s2 = taiga::survival;
    namespace s3 = taiga::stage3;
    const auto& w = sim.world();
    Facts f;
    if (const auto* s = w.tryGetConst<s2::Satiety>(bear)) {
        f.food = Real::fromRatio(s2::foodMilli(*s), 1000);
        f.overflow = Real::fromRatio(s->overflow, 1000);
        f.fish = s->fish;
        f.lost = s->lost != 0;
    }
    if (const auto* t = w.tryGetConst<s2::Trail>(bear)) f.started = t->started;
    if (const auto* h = w.tryGetConst<s2::Hibernation>(bear)) f.sleeping = h->sleepTicks > 0;
    if (const auto* h = w.tryGetConst<taiga::BearHold>(bear)) f.hunting = h->hunting;
    if (const auto* fr = w.resourceConst<taiga::WorldFrost>()) f.surge = taiga::real(fr->surge);
    const auto& hunter = s3::hunter(w, bear);
    f.game = hunter.game;
    f.scentKind = hunter.scentKind; f.scent = hunter.scentKind > 0; f.scentX = hunter.scentX; f.scentZ = hunter.scentZ;
    const auto& d = s3::dynasty(w, bear);
    f.marks = d.marks; f.winters = d.winters; f.alert = d.alert; f.paired = d.paired; f.following = d.following;
    if (const auto* j = w.tryGetConst<s2::DenJob>(bear)) f.den.job = j->state != 0;
    w.eachExistingConst<s2::Den>([&](aiverse::Entity, const s2::Den& den) {
        if (f.den.placed) return;
        f.den.placed = true;
        f.den.ready = den.home();
        f.den.x = Real::fromRatio(den.x, 1000); f.den.z = Real::fromRatio(den.z, 1000);
        f.den.yaw = Real::fromRatio(den.yaw, 1000000);
        f.den.activity = den.activity;
        f.den.progress = Real::fromRatio(den.activity == 2 ? den.lining : den.activity == 1 ? den.dig : 0, 1000000);
    });
    return f;
}

// Satiety to the bear (a cache meal), in %: stage 2's SatietyInbox (milli %).
inline void feed(aiverse::Simulation& sim, aiverse::Entity bear, Real percent) {
    auto& w = sim.world();
    if (!w.has<taiga::survival::SatietyInbox>(bear)) w.add<taiga::survival::SatietyInbox>(bear);
    w.get<taiga::survival::SatietyInbox>(bear).add += (percent * Real::fromInt(1000)).floorInt();
}

}  // namespace taiga::others
