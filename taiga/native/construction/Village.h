// The family camp of the original docs/village.js: once the camp is founded, the family (partner and cubs, moved by
// taiga_family) plans its own buildings (bed, store, wall, roof) around the camp, gathers supplies into a shared stock,
// carries them home, helps the bear at the den and on its funded orders, and builds the camp's sites. This file is
// the planner and the per-worker task machine; the actors walk and animate in taiga_family, which reports arrival.
// Bus per worker i (0 partner, 1..2 cubs): writes taiga_worker<i>_task (Task), _x / _z (walk target), _face_x / _z
// (what it works on), map metres; reads taiga_worker<i>_at (1 arrived, 0 walking, -1 off duty), _px / _pz, _role.
#pragma once
#include "Settlement.h"
#include <array>
#include <string>

namespace taiga::build {

struct Helper {                    // what taiga_family reports for worker i
    bool duty = false;             // _at != -1
    bool arrived = false;          // _at == 1 (at the target published last tick)
    Real x{}, z{};                 // _px / _pz in world metres
    int role = kRoleNone;
};
struct VillageFacts {
    Real clock{};                  // match seconds
    bool started = false, sleeping = false, lost = false, paired = false, following = false;
    int64_t winters = 0;
    int denActivity = 0;           // 1 dig, 2 line (taiga_survival)
    Real denProgress{};
    std::array<Helper, kWorkers> helpers;
    Real seekX{}, seekZ{};         // the node the player's arrow points at (excluded), seek >= 0 only
    bool seeking = false;
};
struct VillageOut {
    Real denHelp{};                // taiga_den_help
    std::vector<std::string> reports;   // village.js report(): story lines
    bool lotsChanged = false;
};

// ---- the den as a work target (village.js camp.site(): work = entrance, centre 2.52 m in)
inline P denCentre(const Den& d) { return point({d.x, d.z}, d.yaw, m::k(2.52)); }

// building.js funded(): the job's lot or a paid order near the camp.
inline int funded(const Settlement& s) {
    if (s.job == Job::Build && s.jobLot >= 0) return s.jobLot;
    for (size_t i = 0; i < s.lots.size(); ++i) {
        const auto& a = s.lots[i];
        if (!a.shared && a.paid && a.progress < 1_fx && m::range(work(a), {s.villageX, s.villageZ}) < 17_fx) return int(i);
    }
    return -1;
}

// building.js help(a, amount): family work on a paid site, unless the bear stands on it.
inline void help(Settlement& s, int index, Real amount, Bear bear, Outcome& out) {
    Lot& a = s.lots[size_t(index)];
    if (!a.paid || a.progress >= 1_fx) return;
    a.blocked = false;
    if (a.kind != kBed)
        for (const auto& [f, r] : bodyShape()) {
            const P q = point({bear.x, bear.z}, bear.yaw, m::k(f));
            if (distance(a, q.x, q.z) < m::k(r) + m::k(.08)) { a.blocked = true; return; }
        }
    a.progress = m::min(1_fx, a.progress + amount);
    if (a.progress < 1_fx) return;
    if (s.job == Job::Build && s.jobLot == index) { s.job = Job::None; s.jobLot = -1; s.walking = false; }
    out.structuresChanged = out.sitesChanged = true;
    out.messages.push_back(std::string(types()[size_t(a.kind)].name) + " · построено вместе");
}

// village.js dry(): on land and clear of trunks.
inline bool dry(const SiteQuery& q, P p) { return q.bank(p.x, p.z) > m::k(.1) && q.clearance(p.x, p.z) > m::k(.45); }
inline Real direction(P a, P b) { return m::atan2r(a.z - b.z, b.x - a.x); }

// village.js workPlaces(): the entrance, then up to four spots around the sides.
inline std::vector<P> workPlaces(const SiteQuery& q, P centre, P entrance, Real entranceYaw, Real depthM, Real widthM) {
    std::vector<P> slots{entrance};
    for (const double angle : {1.57, -1.57, 3.14159265358979, .78, -.78, 2.36, -2.36, 1.14, -1.14}) {
        const Real radius = m::k(1.17) + m::hypot(depthM * m::cosr(m::k(angle)), widthM * m::sinr(m::k(angle)));
        const P s = point(centre, entranceYaw + m::k(angle), -radius);
        bool close = false;
        for (const auto& o : slots) if (m::range(o, s) < m::k(1.53)) close = true;
        if (close || !dry(q, s)) continue;
        if (!dry(q, point(s, direction(s, centre), -m::k(.73)))) continue;
        slots.push_back(s);
        if (slots.size() == 5) break;
    }
    return slots;
}

// village.js found(): the camp starts at `centre` (the first non-hut site or the den's entrance).
inline bool found(Settlement& s, Camp& c, const SiteQuery& q, P centre, Real bearYaw, VillageOut& out, std::string* refusal) {
    if (s.village) return false;
    if (q.bank(centre.x, centre.z) < m::k(.45)) { if (refusal) *refusal = "Выйдите на сухую поляну"; return false; }
    s.village = true; s.villageX = centre.x; s.villageZ = centre.z;
    c = Camp{};
    c.yaw = bearYaw;
    out.reports.push_back("Здесь будет семейный лагерь");
    return true;
}

// village.js assignPlot(): the next building of the plan, facing the camp's clearing.
inline int assignPlot(Settlement& s, Camp& c, const SiteQuery& q, Bear bear, const Den& den) {
    while (c.next < int(kVillagePlan.size())) {
        bool exists = false;
        for (const auto& a : s.lots) if (a.kind == kVillagePlan[size_t(c.next)]) exists = true;
        if (!exists) break;
        ++c.next;
    }
    if (c.next >= int(kVillagePlan.size())) return -1;
    const int kind = kVillagePlan[size_t(c.next)];
    const P v{s.villageX, s.villageZ};
    for (int i = 0; i < 128; ++i) {
        const Real yaw = c.yaw + m::k(1.4) + m::num(c.next) * m::k(2.4) + m::num(i) * m::k(2.4);
        const Real r = m::k(4.9) + m::num(i % 7) * m::k(.81) + m::num(i / 42) * m::k(1.9);
        const P aim = point(v, yaw, r);
        if (m::range(aim, {bear.x, bear.z}) < m::k(2.65)) continue;
        bool near = false;
        for (const auto& b : s.lots) if (m::range(aim, centre(b)) < m::k(3.35) || m::range(aim, work(b)) < 2_fx) near = true;
        if (near) continue;
        if (den.placed && m::range(aim, denCentre(den)) < m::k(3.6)) continue;
        const P local = point(aim, yaw, -m::k(3.3));
        const Check check = blueprint(q, {local.x, local.z, yaw}, s.lots, den, kind, aim.x, aim.z, yaw);
        if (!check.ok() || m::range(work(check.lot), v) > r - m::k(.6)) continue;
        Lot a = check.lot;
        a.shared = true; a.paid = false;
        ++c.next;
        s.lots.push_back(a);
        return int(s.lots.size()) - 1;
    }
    return -1;
}

// village.js describe(): the camp badge and the overview's goal line.
inline std::string describe(const Settlement& s, const Camp& c, const VillageFacts& f) {
    if (!s.village) return "Семейный лагерь";
    if (f.following) return "Семья в походе";
    if (!c.enabled) return "Стройка на паузе";
    int site = -1;
    for (size_t i = 0; i < s.lots.size(); ++i) if (s.lots[i].shared && s.lots[i].progress < 1_fx) { site = int(i); break; }
    if (site >= 0 && s.lots[size_t(site)].blocked) return "Освободите площадку";
    if (f.denActivity == 1) return "Копка · " + std::to_string(m::floor(f.denProgress * 100_fx)) + "%";
    if (f.denActivity == 2) return "Подстилка";
    int a = funded(s);
    if (a < 0) a = site;
    if (a < 0) a = pending(s, {s.villageX, s.villageZ});
    if (a >= 0 && s.lots[size_t(a)].progress < 1_fx) {
        const auto& lot = s.lots[size_t(a)];
        return std::string(types()[size_t(lot.kind)].name) + " · " + (!lot.paid ? std::string("сбор") : std::to_string(m::floor(lot.progress * 100_fx)) + "%");
    }
    int done = 0;
    for (const auto& lot : s.lots) if (lot.progress >= 1_fx) ++done;
    return "Готово построек · " + std::to_string(done);
}

// The text of a worker's task (village.js a.task) for the camp overview.
inline std::string taskText(const Settlement& s, const Worker& w) {
    switch (w.task) {
    case kTaskPatrol: return "Обходит лагерь";
    case kTaskBerries: return "Ищет ягоды";
    case kTaskRest: return "Отдыхает";
    case kTaskCarry: return std::string("Несёт ") + kCargo[size_t(std::max(0, w.haul))];
    case kTaskDen: return "Помогает у берлоги";
    case kTaskHelp: return "Помогает вам";
    case kTaskBuild: {
        for (const auto& a : s.lots) if (a.shared && a.progress < 1_fx) return std::string("Строит · ") + types()[size_t(a.kind)].name;
        return "Строит";
    }
    case kTaskSeek: return std::string("Ищет ") + kCargo[size_t(w.node.kind)];
    case kTaskGather: return std::string("Собирает ") + kCargo[size_t(w.node.kind)];
    default: return "Идёт в лагерь";
    }
}

// One tick of village.js step(dt).
inline void villageStep(Settlement& s, Camp& c, const SiteQuery& q, Bear bear, const Den& den, const VillageFacts& f,
                        Real dt, Outcome& out, VillageOut& vo) {
    for (auto& w : c.crew) { w.task = kTaskNone; w.face = false; }
    if (!s.village && f.started && den.placed) {
        std::string why;
        found(s, c, q, {den.x, den.z}, bear.yaw, vo, &why);
    }
    if (!s.village) return;
    const bool rest = f.sleeping || !c.enabled || f.lost;
    std::array<int, kWorkers> order{};
    int count = 0;
    for (int i = 0; i < kWorkers; ++i) {
        const Helper& h = f.helpers[size_t(i)];
        if (!h.duty || rest || h.role == kRoleGrownCub) { c.crew[size_t(i)].hasNode = false; continue; }
        order[size_t(count++)] = i;
    }
    // Family members take the first shifts; cubs first, then the partner (village.js sort).
    auto rank = [&](int i) { const int r = f.helpers[size_t(i)].role; return (r == kRoleCub ? 2 : 0) + (r == kRolePartner || r == kRoleMother ? 1 : 0); };
    std::stable_sort(order.begin(), order.begin() + count, [&](int a, int b) { return rank(a) > rank(b); });
    if (!count) return;
    const P v{s.villageX, s.villageZ};
    int site = -1;
    if (f.paired) {
        for (size_t i = 0; i < s.lots.size(); ++i) if (s.lots[i].shared && s.lots[i].progress < 1_fx) { site = int(i); break; }
        const bool home = den.placed;  // camp.calendar.home: the family has a den
        if (home && site < 0 && f.clock >= c.nextPlot && c.next < int(kVillagePlan.size())) {
            site = assignPlot(s, c, q, bear, den);
            c.nextPlot = f.clock + 4_fx;
            if (site >= 0) vo.lotsChanged = true;
        }
        if (c.lastYear != f.winters || f.clock >= c.nextScan) {
            c.lastYear = f.winters; c.nextScan = f.clock + 5_fx;
            c.forest = (home && c.next < int(kVillagePlan.size())) || site >= 0 ? supplies(q, v, s.used, 3) : std::vector<Node>{};
        }
        if (site >= 0 && !s.lots[size_t(site)].paid) {
            const auto& cost = types()[size_t(s.lots[size_t(site)].kind)].cost;
            bool enough = true;
            for (int i = 0; i < kResources; ++i) if (cost[size_t(i)] > c.stock[size_t(i)]) enough = false;
            if (enough) {
                for (int i = 0; i < kResources; ++i) c.stock[size_t(i)] -= cost[size_t(i)];
                s.lots[size_t(site)].paid = true;
                vo.lotsChanged = true;
            }
        }
    }
    const int pendingLot = funded(s);
    const bool digging = den.placed && (f.denActivity == 1 || f.denActivity == 2);
    Stock want{0, 0, 0};
    if (site >= 0 && !s.lots[size_t(site)].paid) want = types()[size_t(s.lots[size_t(site)].kind)].cost;
    Stock reserve = want;
    for (int k = c.next; k < std::min<int>(c.next + 2, int(kVillagePlan.size())); ++k)
        for (int i = 0; i < kResources; ++i) reserve[size_t(i)] += types()[size_t(kVillagePlan[size_t(k)])].cost[size_t(i)];
    std::vector<int64_t> booked;
    Stock incoming{0, 0, 0};
    auto taken = [&](const Node& n) { return std::find(s.used.begin(), s.used.end(), cellId(n.cx, n.cz)) != s.used.end(); };
    auto seekTarget = [&](const Node& n) { return f.seeking && n.x == f.seekX && n.z == f.seekZ; };
    for (int k = 0; k < count; ++k) {
        Worker& a = c.crew[size_t(order[size_t(k)])];
        if (a.hasNode && (f.clock > a.deadline || taken(a.node) || seekTarget(a.node) || a.nodeYear != f.winters)) a.hasNode = false;
        if (a.haul >= 0) incoming[size_t(a.haul)] += kLoad[size_t(a.haul)];
        if (a.hasNode) { booked.push_back(cellId(a.node.cx, a.node.cz)); incoming[size_t(a.node.kind)] += kLoad[size_t(a.node.kind)]; }
    }
    int assigned = 0, builders = 0;
    for (int k = 0; k < count; ++k) {
        const int index = order[size_t(k)];
        Worker& a = c.crew[size_t(index)];
        const Helper& h = f.helpers[size_t(index)];
        const P me{h.x, h.z};
        const bool young = h.role == kRoleCub;
        const bool companion = h.role == kRoleMother || young;
        const Real scale = young ? m::k(.46) : 1_fx;
        auto nearby = [&](P t) { return m::range(t, v) < 17_fx && (!companion || m::range(t, v) < 9_fx); };
        // walk(): publish the target; arrived when taiga_family reports arrival at the same target.
        auto walk = [&](P t) {
            const bool same = m::hypot(a.tx - t.x, a.tz - t.z) <= m::k(.4);
            a.tx = t.x; a.tz = t.z;
            return same && h.arrived;
        };
        auto labor = [&](P t) { a.face = true; a.fx = t.x; a.fz = t.z; };
        int target = -2;   // -1 the den, >= 0 a lot
        P targetCentre, targetWork;
        Real targetYaw{}, targetDepth{}, targetWidth{};
        if (digging && nearby(denCentre(den))) {
            target = -1; targetCentre = denCentre(den); targetWork = {den.x, den.z}; targetYaw = den.yaw;
            targetDepth = m::k(1.28); targetWidth = m::k(1.37);
        } else if (pendingLot >= 0 && nearby(centre(s.lots[size_t(pendingLot)]))) {
            const auto& lot = s.lots[size_t(pendingLot)];
            target = pendingLot; targetCentre = centre(lot); targetWork = work(lot); targetYaw = lot.workYaw;
            targetDepth = depth(lot.kind); targetWidth = width(lot.kind);
        }
        std::vector<P> shiftPlaces;
        if (target != -2) shiftPlaces = workPlaces(q, targetCentre, targetWork, targetYaw, targetDepth, targetWidth);
        const bool shift = target != -2 && size_t(assigned + 1) < shiftPlaces.size();
        std::vector<P> sitePlaces;
        bool slot = false;
        if (site >= 0) {
            const auto& lot = s.lots[size_t(site)];
            if (lot.paid && lot.progress < 1_fx && nearby(centre(lot))) {
                sitePlaces = workPlaces(q, centre(lot), work(lot), lot.workYaw, depth(lot.kind), width(lot.kind));
                slot = size_t(builders) < sitePlaces.size();
            }
        }
        auto idle = [&]() {
            const int64_t turn = m::floor(f.clock / 10_fx) + index;
            const Real yaw = c.yaw + m::num(index) * m::k(2.4) + m::num(turn) * m::k(.7);
            a.task = kTaskPatrol;
            if (walk(point(v, yaw, m::k(2.4) + m::num(index % 3) * m::k(.65)))) a.task = turn % 2 ? kTaskBerries : kTaskRest;
        };
        if (a.haul >= 0) {
            const int kind = a.haul;
            a.task = kTaskCarry;
            const bool toSite = site >= 0 && !s.lots[size_t(site)].paid && (!companion || m::range(centre(s.lots[size_t(site)]), v) < 8_fx);
            if (walk(toSite ? work(s.lots[size_t(site)]) : v)) { c.stock[size_t(kind)] += kLoad[size_t(kind)]; a.haul = -1; }
        } else if (shift && assigned < 3) {
            ++assigned;
            a.task = target == -1 ? kTaskDen : kTaskHelp;
            if (walk(shiftPlaces[size_t(assigned)])) {
                labor(targetCentre);
                if (target == -1) vo.denHelp = vo.denHelp + m::k(.52) * scale;
                else help(s, target, dt * scale * m::k(.165), bear, out);
            }
        } else if (slot && builders < 4) {
            a.task = kTaskBuild;
            const P spot = sitePlaces[size_t(builders)];
            ++builders;
            if (walk(spot)) {
                labor(centre(s.lots[size_t(site)]));
                const Real before = s.lots[size_t(site)].progress;
                help(s, site, dt * scale / m::k(villageDuration(s.lots[size_t(site)].kind)), bear, out);
                if (before < 1_fx && s.lots[size_t(site)].progress >= 1_fx) {
                    vo.reports.push_back(std::string("Построено в лагере · ") + types()[size_t(s.lots[size_t(site)].kind)].name);
                    c.nextPlot = f.clock + 2_fx; c.nextScan = Real{};
                }
            }
        } else {
            if (!a.hasNode) {
                Real best = m::num(1000000);
                for (const auto& n : c.forest) {
                    const int64_t id = cellId(n.cx, n.cz);
                    if (taken(n) || std::find(booked.begin(), booked.end(), id) != booked.end() || seekTarget(n) ||
                        c.stock[size_t(n.kind)] + incoming[size_t(n.kind)] >= reserve[size_t(n.kind)]) continue;
                    if (companion && (m::range({n.x, n.z}, v) > m::k(7.8) || (young && n.kind == 0))) continue;
                    const Real value = m::range(me, {n.x, n.z}) + m::range({n.x, n.z}, v) * m::k(.38) -
                                       (want[size_t(n.kind)] > c.stock[size_t(n.kind)] + incoming[size_t(n.kind)] ? 60_fx : Real{});
                    if (value < best) { best = value; a.node = n; a.hasNode = true; a.nodeYear = f.winters; }
                }
                if (a.hasNode) {
                    booked.push_back(cellId(a.node.cx, a.node.cz)); incoming[size_t(a.node.kind)] += kLoad[size_t(a.node.kind)];
                    a.harvest = Real{}; a.deadline = f.clock + 25_fx;
                }
            }
            if (!a.hasNode) idle();
            else if (f.clock > a.deadline || (companion && m::range({a.node.x, a.node.z}, v) > 9_fx)) { a.hasNode = false; idle(); }
            else {
                a.task = kTaskSeek;
                if (walk({a.node.x, a.node.z})) {
                    labor({a.node.x, a.node.z});
                    a.task = kTaskGather;
                    a.harvest = a.harvest + dt;
                    if (a.harvest > m::k(1.24)) {
                        if (!taken(a.node)) { s.used.push_back(cellId(a.node.cx, a.node.cz)); a.haul = a.node.kind; }
                        a.hasNode = false;
                    }
                }
            }
        }
    }
}

}  // namespace taiga::build
