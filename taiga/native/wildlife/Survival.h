// Stage 2's state as stage 3 reads it (survival/Components.h, carried here until both PRs merge): the satiety,
// calendar, hibernation, trail and den, with defaults while taiga_survival is not loaded; and the two inboxes stage 3
// writes (SatietyInbox on the bear: food from prey, bites and fire; SalmonCatch on a salmon: held in the jaws, bite).
// Stage 2's units: milli % for food, world millimetres for positions; returned here in % and map metres.
#pragma once
#include "../survival/Components.h"
#include "../core/TaigaWorld.h"
#include "engine/core/Fixed.h"
#include "engine/sim/Simulation.h"

namespace taiga::s2 {

using aiverse::Entity;
using Fixed = aiverse::Real;

inline const taiga::survival::Year* year(const aiverse::Simulation& sim) { return sim.world().resourceConst<taiga::survival::Year>(); }
inline int season(const aiverse::Simulation& sim) { const auto* y = year(sim); return y ? y->season : 0; }   // 0 autumn, 1 winter, 2 spring, 3 summer
inline int64_t years(const aiverse::Simulation& sim) { const auto* y = year(sim); return y ? y->years : 0; }
inline bool winter(const aiverse::Simulation& sim) { const auto* y = year(sim); return y && y->winter(); }

inline const taiga::survival::Satiety* satiety(const aiverse::Simulation& sim, Entity bear) { return sim.world().tryGetConst<taiga::survival::Satiety>(bear); }
inline Fixed food(const aiverse::Simulation& sim, Entity bear) {   // JS state.food, 0..100
    const auto* s = satiety(sim, bear);
    return s ? Fixed::fromRatio(taiga::survival::foodMilli(*s), 1000) : Fixed{};
}
inline int64_t fish(const aiverse::Simulation& sim, Entity bear) { const auto* s = satiety(sim, bear); return s ? s->fish : 0; }
inline bool lost(const aiverse::Simulation& sim, Entity bear) { const auto* s = satiety(sim, bear); return s && s->lost != 0; }
inline bool meal(const aiverse::Simulation& sim, Entity bear) { const auto* s = satiety(sim, bear); return s && s->mealUntil > int64_t(sim.tick()); }
inline bool sleeping(const aiverse::Simulation& sim, Entity bear) {
    const auto* h = sim.world().tryGetConst<taiga::survival::Hibernation>(bear);
    return h && h->sleepTicks > 0;
}
inline const taiga::survival::Trail* trail(const aiverse::Simulation& sim, Entity bear) { return sim.world().tryGetConst<taiga::survival::Trail>(bear); }
inline bool started(const aiverse::Simulation& sim, Entity bear) { const auto* t = trail(sim, bear); return t && t->started; }
// the nearest shown salmon within 31 m (map metres)
inline bool fishNear(const aiverse::Simulation& sim, Entity bear, Fixed& x, Fixed& z) {
    const auto* t = trail(sim, bear);
    if (!t || !t->fishNear) return false;
    x = taiga::real(taiga::toMapX(double(t->nearX) / 1000)); z = taiga::real(taiga::toMapZ(double(t->nearZ) / 1000));
    return true;
}

// The den mound (one entity of rules type "den").
inline const taiga::survival::Den* den(const aiverse::Simulation& sim) {
    const taiga::survival::Den* found = nullptr;
    sim.world().eachExistingConst<taiga::survival::Den>([&](Entity, const taiga::survival::Den& d) { if (!found) found = &d; });
    return found;
}
inline bool denReady(const aiverse::Simulation& sim) { const auto* d = den(sim); return d && d->home(); }
inline bool shelter(const aiverse::Simulation& sim) { const auto* d = den(sim); return d && d->shelter; }
inline bool denAt(const aiverse::Simulation& sim, Fixed& x, Fixed& z) {
    const auto* d = den(sim);
    if (!d) return false;
    x = taiga::real(taiga::toMapX(double(d->x) / 1000)); z = taiga::real(taiga::toMapZ(double(d->z) / 1000));
    return true;
}

// Inboxes (stage 2 consumes them every tick).
inline int64_t milli(Fixed percent) { return (percent * 1000).raw >> 16; }
inline taiga::survival::SatietyInbox& inbox(aiverse::Simulation& sim, Entity bear) {
    auto* i = sim.world().tryGet<taiga::survival::SatietyInbox>(bear);
    return i ? *i : sim.world().add<taiga::survival::SatietyInbox>(bear);
}
inline void addFood(aiverse::Simulation& sim, Entity bear, Fixed percent) { inbox(sim, bear).add += milli(percent); }
inline void loseFood(aiverse::Simulation& sim, Entity bear, Fixed percent) { inbox(sim, bear).loss += milli(percent); }
inline taiga::survival::SalmonCatch& salmonCatch(aiverse::Simulation& sim, Entity salmon) {
    auto* c = sim.world().tryGet<taiga::survival::SalmonCatch>(salmon);
    return c ? *c : sim.world().add<taiga::survival::SalmonCatch>(salmon);
}
// Salmon.food of a salmon in % (26, 34 in a run), 0 when unknown
inline Fixed salmonFood(const aiverse::Simulation& sim, Entity salmon) {
    const auto* s = sim.world().tryGetConst<taiga::survival::Salmon>(salmon);
    return s ? Fixed::fromRatio(s->food, 1000) : Fixed{};
}

// Stage 3 adds the inboxes, so saves must carry them even when taiga_survival is not loaded (its setup registers
// the same ids only when missing).
inline void registerInboxes(aiverse::Simulation& sim) {
    auto has = [&](const char* id) { for (const auto& s : sim.persistentEcs().schemas()) if (s.id == id) return true; return false; };
    if (!has("taiga.survival.satiety_inbox")) sim.registerPersistentComponent<taiga::survival::SatietyInbox>("taiga.survival.satiety_inbox", 1);
    if (!has("taiga.survival.salmon_catch")) sim.registerPersistentComponent<taiga::survival::SalmonCatch>("taiga.survival.salmon_catch", 1);
}

}  // namespace taiga::s2
