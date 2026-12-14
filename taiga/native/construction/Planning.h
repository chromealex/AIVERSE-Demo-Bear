// The planning mode of the original docs/construction.js: the panel of seven buttons (den, wall, roof, bed, store,
// remove, hut), the aimed ghost site with its reason / cost / confirm texts (preview), the first free spot around the
// bear when a kind is chosen (choose), turning by an eighth of a half-turn, nudging the aim and pointing at the
// ground, and confirming (commit). State lives in Settlement (plan, planKind, aim*); the module feeds the bear.
// The family den is taiga_survival's: its button sends that module's build_den command with the aim, so here it
// only gets a starting spot and the texts that need no den search.
#pragma once
#include "Settlement.h"

namespace taiga::build {

enum PlanId : int { kPlanDen = 0, kPlanWall, kPlanRoof, kPlanBed, kPlanStore, kPlanRemove, kPlanHut, kPlanIds };
inline constexpr const char* kPlanNames[kPlanIds] = {"Берлога", "Заслон", "Навес", "Лежанка", "Тайник", "Разобрать", "Стоянка"};
inline constexpr const char* kDenInfo = "Зимовка семьи. Выкопайте нору и устелите дно сухой травой.";
inline constexpr const char* kRemoveInfo = "Укажите постройку. Материалы вернутся в запас. Семейная берлога останется на месте.";

// Building kind of a plan button (-1: den or remove).
inline int kindOfPlan(int id) {
    switch (id) {
    case kPlanWall: return kWall;
    case kPlanRoof: return kRoof;
    case kPlanBed: return kBed;
    case kPlanStore: return kStore;
    case kPlanHut: return kHut;
    default: return -1;
    }
}
inline int planOfKind(int kind) {
    switch (kind) {
    case kWall: return kPlanWall;
    case kRoof: return kPlanRoof;
    case kBed: return kPlanBed;
    case kStore: return kPlanStore;
    default: return kPlanHut;
    }
}
inline const char* planInfo(int id) {
    if (id == kPlanDen) return kDenInfo;
    if (id == kPlanRemove) return kRemoveInfo;
    return types()[size_t(kindOfPlan(id))].info;
}

struct Considered {          // building.js consider(aim)
    Check check;             // building kinds
    Removal removal;         // remove
    bool remove = false;
    std::string error() const { return remove ? removal.error : check.error; }
};
inline Considered consider(const SiteQuery& q, Bear bear, const Settlement& s, const Den& den, int id, Real x, Real z, Real yaw) {
    Considered c;
    if (id == kPlanRemove) { c.remove = true; c.removal = pickRemoval(bear, s.lots, x, z); return c; }
    if (id == kPlanDen) return c;  // judged by taiga_survival when the den button is confirmed
    c.check = blueprint(q, bear, s.lots, den, kindOfPlan(id), x, z, yaw);
    return c;
}

// The texts of the panel for the current aim (construction.js preview).
struct Preview {
    std::string reason, cost, ok;
    bool bad = false, enabled = false;
    Lot ghost;               // what the site would look like (the aimed lot, or the lot to remove)
    bool ghostShown = false, ghostRemove = false;
};
inline std::string costText(const Stock& c) {
    std::string out;
    for (int i = 0; i < kResources; ++i) {
        if (!c[size_t(i)]) continue;
        if (!out.empty()) out += "   ·   ";
        out += std::string(resourceNames()[size_t(i)]) + " " + std::to_string(c[size_t(i)]);
    }
    return out;
}
inline Preview preview(const SiteQuery& q, Bear bear, const Settlement& s, const Den& den) {
    Preview p;
    const int id = s.planKind;
    if (id == kPlanDen) {
        p.reason = den.placed ? "Берлога уже размечена" : "";
        p.bad = den.placed;
        p.cost = "Нужны только лапы";
        p.ok = "Разметить вход";
        p.enabled = !den.placed;
        return p;
    }
    const Considered c = consider(q, bear, s, den, id, s.aimX, s.aimZ, s.aimYaw);
    const std::string error = c.error();
    p.bad = !error.empty();
    p.enabled = error.empty();
    if (c.remove) {
        const int i = c.removal.index;
        if (i < 0) { p.reason = error; p.ok = "В очередь"; return p; }
        const Lot& a = s.lots[size_t(i)];
        p.reason = !error.empty() ? error : std::string("Разобрать · ") + types()[size_t(a.kind)].name;
        const std::string cost = costText(a.paid ? types()[size_t(a.kind)].cost : a.delivered);
        p.cost = !a.paid && cost.empty() ? std::string("Материалы ещё не потрачены") : a.shared ? std::string("Вернётся в общий запас") : "Вернётся · " + cost;
        p.ok = a.progress < 1_fx ? "Отменить заказ" : "Разобрать";
        p.ghost = a; p.ghostShown = true; p.ghostRemove = true;
        return p;
    }
    p.reason = !error.empty() ? error : c.check.snapped ? "Стыкуется с заслоном" : "Место свободно";
    p.cost = costText(types()[size_t(kindOfPlan(id))].cost);
    p.ok = "В очередь";
    p.ghost = c.check.lot; p.ghostShown = true;
    return p;
}

// Pick a kind and put the aim on the first spot that works (construction.js choose).
inline void choose(const SiteQuery& q, Bear bear, Settlement& s, const Den& den, int id) {
    if (id < 0 || id >= kPlanIds) return;
    if (id == kPlanDen && den.placed) return;
    s.planKind = id;
    const P me{bear.x, bear.z};
    P pos = point(me, bear.yaw, m::k(id == kPlanDen ? 2.52 : 2.7));
    if (id == kPlanRemove) {
        int best = -1;
        for (size_t i = 0; i < s.lots.size(); ++i) {
            const Real d = m::range(centre(s.lots[i]), me);
            if (d < m::k(6.5) && (best < 0 || d < m::range(centre(s.lots[size_t(best)]), me))) best = int(i);
        }
        if (best >= 0) pos = centre(s.lots[size_t(best)]);
    }
    s.aimX = pos.x; s.aimZ = pos.z; s.aimYaw = bear.yaw;
    if (id == kPlanRemove || id == kPlanDen) return;
    if (consider(q, bear, s, den, id, s.aimX, s.aimZ, s.aimYaw).error().empty()) return;
    for (int i = 1; i <= 48; ++i) {
        const Real yaw = bear.yaw + m::num((i + 1) / 2) * m::num(i % 2 ? -1 : 1) * m::pi() / 8_fx;
        const P t = point(me, yaw, m::k(2.86) + m::k(1.4) * m::num((i - 1) / 16));
        if (consider(q, bear, s, den, id, t.x, t.z, yaw).error().empty()) { s.aimX = t.x; s.aimZ = t.z; s.aimYaw = yaw; return; }
    }
}

// Open the panel (construction.js open). Returns the refusal, empty when it opened.
inline std::string open(const SiteQuery& q, Bear bear, Settlement& s, const Den& den, bool busy) {
    if (busy || s.job != Job::None) return "Сначала завершите действие";
    s.plan = true;
    const int a = pending(s, {bear.x, bear.z});
    choose(q, bear, s, den, a >= 0 ? planOfKind(s.lots[size_t(a)].kind) : den.placed ? kPlanWall : kPlanDen);
    return "";
}
inline void close(Settlement& s) { s.plan = false; }

// Turn the ghost by pi/8 (Q / E and the arrow buttons).
inline void rotate(Settlement& s, int sign) {
    if (s.planKind != kPlanRemove) s.aimYaw = s.aimYaw + m::num(sign) * m::pi() / 8_fx;
}
// Move the aim by (forward, right) metres in the bear's frame, kept within 6.75 m (WASD / arrows: 0.32 m a press).
inline bool nudge(Bear bear, Settlement& s, Real forward, Real right) {
    const P q = point({s.aimX, s.aimZ}, bear.yaw, forward, right);
    if (m::range(q, {bear.x, bear.z}) > m::k(6.75)) return false;
    s.aimX = q.x; s.aimZ = q.z;
    return true;
}
// A point on the ground (pointer down / drag), pulled in to 6.7 m from the bear (construction.js locate).
inline void aimAt(Bear bear, Settlement& s, Real x, Real z) {
    const Real d = m::hypot(x - bear.x, z - bear.z);
    const Real k = d > Real{} ? m::min(1_fx, m::k(6.7) / d) : 1_fx;
    s.aimX = bear.x + k * (x - bear.x); s.aimZ = bear.z + k * (z - bear.z);
}

// Confirm the aimed site (construction.js confirm → building.js commit). The den is confirmed by taiga_survival.
inline bool confirm(const SiteQuery& q, Bear bear, Settlement& s, const Den& den, Outcome& out) {
    if (!s.plan || s.planKind == kPlanDen) return false;
    const Considered c = consider(q, bear, s, den, s.planKind, s.aimX, s.aimZ, s.aimYaw);
    if (!c.error().empty() || s.job != Job::None) return false;
    const bool ok = c.remove ? remove(s, c.removal.index, out) : place(s, c.check, out, bear.yaw);
    if (ok) choose(q, bear, s, den, s.planKind);
    return ok;
}

// «К стройке» (finishPlan) and the order list (focus) and the stock buttons (seek).
inline void finish(Settlement& s, int focus, Outcome& out) {
    s.focus = focus;
    s.seek = -1;
    s.plan = false;
    out.story = "Идите по стрелке. У площадки доставьте материалы или начните стройку";
    out.storySeconds = 4;
}
inline void seekResource(Settlement& s, int resource, Outcome& out) {
    if (resource < 0 || resource >= kResources) return;
    s.seek = resource;
    s.plan = false;
    out.story = "Идите по стрелке. У материала нажмите «Собрать»";
    out.storySeconds = 4;
}

}  // namespace taiga::build
