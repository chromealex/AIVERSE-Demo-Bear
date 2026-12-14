// Building kinds, footprints and the placement check of the original docs/building.js (types, point, geometryOf,
// intersects, blocksWork, entrance, blueprint, supplies), on the simulation scalar. Pure functions: the world is
// reached through SiteQuery callbacks that the module fills from the engine (heightfield ground, taiga_survival's
// shore, static obstacles). Costs go through the engine's construction package (aiverselib/gameplay/Construction.h:
// checkCosts, refund) so previews and commands use one resource check.
#pragma once
#include "../shared/TaigaMath.h"
#include "../shared/TaigaTerrain.h"
#include <aiverselib/gameplay/Construction.h>
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace taiga::build {

using aiverse::Real;
using aiverse::operator""_fx;
using m::P;

enum Kind : int { kWall = 0, kRoof = 1, kBed = 2, kStore = 3, kHut = 4, kKinds = 5 };
inline constexpr int kResources = 3;  // logs, branches, grass
using Stock = std::array<int64_t, kResources>;

struct TypeDef {
    const char* id;       // rules.json unit type of the finished structure
    const char* name;     // Russian name of the original
    Stock cost;
    double depth, width, height;
    double seconds;       // build time at strength 0 (building.js update)
    const char* info;
};
// docs/building.js `types` (the family den is taiga_survival's and is not built here).
inline const std::array<TypeDef, kKinds>& types() {
    static const std::array<TypeDef, kKinds> t{{
        {"wall", "Заслон", {2, 1, 0}, .23, 1.33, 1.06, 3.3, "Защищает от ветра. В радиусе 9 м от берлоги экономит 4% сытости за зиму."},
        {"roof", "Навес", {3, 4, 1}, .87, 1.31, 1.46, 4.7, "В пределах 5 м волк отнимает на 70% меньше сил у медвежат."},
        {"bed", "Лежанка", {0, 2, 3}, .67, .96, .16, 2.4, "Стоя на лежанке, семья голодает вдвое медленнее. У берлоги экономит ещё 3% сытости."},
        {"store", "Тайник", {1, 2, 1}, .6, .73, .6, 3.0, "Сохраняет до 40% лишней сытости от добычи в радиусе 35 м. Подойдите, чтобы поесть."},
        {"hut", "Стоянка", {2, 2, 1}, 1.04, 1.26, 1.95, 7.0, "Запас еды до 40% и отдых у входа. Укажите стоянку в журнале, чтобы найти дорогу назад."},
    }};
    return t;
}
inline const std::array<const char*, kResources>& resourceNames() {
    static const std::array<const char*, kResources> r{"Брёвна", "Ветки", "Трава"};
    return r;
}
inline std::optional<int> kindOf(const std::string& id) {
    for (int k = 0; k < kKinds; ++k) if (id == types()[size_t(k)].id) return k;
    return std::nullopt;
}
inline Real depth(int k) { return m::k(types()[size_t(k)].depth); }
inline Real width(int k) { return m::k(types()[size_t(k)].width); }

// One building site or finished building (JS settlement lots[]).
struct Lot {
    int kind = kWall;
    Real x{}, z{}, y{}, yaw{};        // centre, ground height, radians (original convention)
    Real progress{};                  // 0..1, 1 = finished
    bool paid = false;                // the full cost was taken from the stock
    Stock delivered{0, 0, 0};         // partial deliveries of an unpaid order
    Real workX{}, workZ{}, workYaw{}; // where the bear stands to build (entrance)
    Real food{};                      // cache content, satiety % (store and hut, max 40)
    bool shared = false;              // planned and built by the family camp (village.js), paid from its stock
    bool blocked = false;             // the family can't build it: the bear stands on it (building.js help)
    uint64_t entity = 0;              // the lot's ECS entity (Entity::packed), 0 until it is stored (Ecs.h)
    bool operator==(const Lot&) const = default;
};

// building.js point(a, u, v): u forward, v to the right.
inline P point(P a, Real yaw, Real u, Real v = Real{}) {
    const Real c = m::cosr(yaw), s = m::sinr(yaw);
    return {a.x + c * u + s * v, a.z - s * u + c * v};
}
inline P centre(const Lot& a) { return {a.x, a.z}; }
inline P work(const Lot& a) { return {a.workX, a.workZ}; }

// world.js offset/distance over geometryOf(a): a capsule of radius `depth` along the lot's width.
inline Real distance(const Lot& a, Real x, Real z) {
    const Real r = depth(a.kind), half = m::max(Real{}, width(a.kind) - r);
    const Real dx = m::sinr(a.yaw), dz = m::cosr(a.yaw);
    Real u = x - a.x, v = z - a.z;
    if (half > Real{}) {
        const Real p = m::clamp(dx * u + dz * v, -half, half);
        u = u - dx * p; v = v - dz * p;
    }
    return m::hypot(u, v) - r;
}

// The bear's body as five circles along its spine (world.js shape: [forward offset, radius]).
inline const std::array<std::pair<double, double>, 5>& bodyShape() {
    static const std::array<std::pair<double, double>, 5> s{{{.993, .27}, {.51, .413}, {-.04, .454}, {-.584, .441}, {-.87, .291}}};
    return s;
}

// Separating axes of two oriented footprints (building.js intersects).
inline bool intersects(const Lot& a, const Lot& b, Real margin) {
    for (const Real turn : {a.yaw, b.yaw}) {
        auto extent = [&](const Lot& o) { return depth(o.kind) * m::abs(m::cosr(turn - o.yaw)) + width(o.kind) * m::abs(m::sinr(turn - o.yaw)); };
        auto span = [&](const Lot& o) { return width(o.kind) * m::abs(m::cosr(turn - o.yaw)) + depth(o.kind) * m::abs(m::sinr(turn - o.yaw)); };
        const Real x = b.x - a.x, z = b.z - a.z;
        if (m::abs(x * m::cosr(turn) - z * m::sinr(turn)) >= extent(a) + extent(b) + margin ||
            m::abs(x * m::sinr(turn) + z * m::cosr(turn)) >= span(a) + span(b) + margin) return false;
    }
    return true;
}
// Would lot `a` stand on the spot where the bear works on another site (building.js blocksWork)?
inline bool blocksWork(const Lot& a, P at, Real yaw) {
    if (a.kind == kBed) return false;
    for (const auto& [f, r] : bodyShape()) {
        const P q = point(at, yaw, m::k(f));
        if (distance(a, q.x, q.z) < m::k(r) + m::k(.08)) return true;
    }
    return false;
}

// What the module knows about the world around a site.
struct SiteQuery {
    std::function<Real(Real, Real)> bank;       // shore distance in metres, negative in water (taiga_survival)
    std::function<Real(Real, Real)> ground;     // ground height
    std::function<Real(Real, Real)> clearance;  // distance to the nearest obstacle edge of world.near (large when none)
    std::function<Real(Real, Real)> unbuilt;    // the same without finished structures (building.js obstacles)
    std::function<Real(Real, Real)> unstumped;  // the same without stumps (village.js dry)
    Real natural(Real x, Real z) const { return unbuilt ? unbuilt(x, z) : clearance(x, z); }
    Real open(Real x, Real z) const { return unstumped ? unstumped(x, z) : clearance(x, z); }
};
struct Bear { Real x{}, z{}, yaw{}; };
struct Den { bool placed = false; Real x{}, z{}, yaw{}; };  // entrance in world metres (bus taiga_den_x/z are map metres), yaw in radians

struct Check {
    Lot lot;
    std::string error;  // empty: the site can be placed
    bool snapped = false;  // a wall end joined another wall (preview: «Стыкуется с заслоном»)
    bool ok() const { return error.empty(); }
};

// building.js entrance(): a free side to stand on while building.
inline std::optional<std::array<Real, 3>> entrance(const SiteQuery& q, const std::vector<Lot>& lots, const Lot& a) {
    const Real u = depth(a.kind) + m::k(1.32);
    for (const int sign : {-1, 1}) {
        const P w = point(centre(a), a.yaw, u * m::num(sign));
        const Real yaw = a.yaw + (sign > 0 ? m::pi() : Real{});
        if (q.bank(w.x, w.z) < m::k(.15)) continue;
        bool blocked = false;
        for (const auto& [f, r] : bodyShape()) {
            const P b = point(w, yaw, m::k(f));
            if (q.clearance(b.x, b.z) < m::k(r) + m::k(.035)) { blocked = true; break; }
        }
        if (blocked) continue;
        for (const auto& b : lots) if (b.progress < 1_fx && blocksWork(b, w, yaw)) { blocked = true; break; }
        if (blocked) continue;
        return std::array<Real, 3>{w.x, w.z, yaw};
    }
    return std::nullopt;
}

inline constexpr double kReach = 6.5;  // metres from the bear to a site

// building.js blueprint() for a new site of `kind` aimed at (x, z, yaw).
inline Check blueprint(const SiteQuery& q, Bear bear, const std::vector<Lot>& lots, const Den& den, int kind, Real x, Real z, Real yaw) {
    Check c;
    Lot& a = c.lot;
    a.kind = kind; a.x = x; a.z = z; a.yaw = yaw;
    const Real w = width(kind);
    bool snapped = false;
    if (kind == kWall) {  // snap wall ends together
        Real snap = m::k(.68), ddx{}, ddz{};
        bool found = false;
        for (const auto& o : lots) {
            if (o.kind != kWall) continue;
            for (int i : {-1, 1}) for (int j : {-1, 1}) {
                const P e = point(centre(o), o.yaw, Real{}, w * m::num(i)), f = point(centre(a), a.yaw, Real{}, w * m::num(j));
                const Real d = m::range(e, f);
                if (d < snap) { snap = d; ddx = e.x - f.x; ddz = e.z - f.z; found = true; }
            }
        }
        if (found) { a.x = a.x + ddx; a.z = a.z + ddz; snapped = true; c.snapped = true; }
    }
    a.y = q.ground(a.x, a.z);
    const P me{bear.x, bear.z};
    auto fail = [&](const char* why) { c.error = why; return c; };
    if (m::range(centre(a), me) > m::k(kReach)) return fail("Подойдите ближе · максимум 6,5 м");
    if (q.bank(a.x, a.z) < m::k(.6)) return fail("Здесь вода. Выберите сухое место");
    for (const auto& b : lots) {
        bool joined = false;
        if (snapped && b.kind == kWall && m::range(centre(a), centre(b)) > m::k(1.65))
            for (int i : {-1, 1}) for (int j : {-1, 1})
                if (m::range(point(centre(a), a.yaw, Real{}, w * m::num(i)), point(centre(b), b.yaw, Real{}, w * m::num(j))) < m::k(.001)) joined = true;
        if (b.progress < 1_fx && blocksWork(a, work(b), b.workYaw)) return fail("Оставьте проход к другой стройке");
        if (!joined && intersects(a, b, m::k(.12))) return fail("Место занято постройкой");
    }
    if (den.placed) {
        const P denCentre = point({den.x, den.z}, den.yaw, m::k(2.52));
        if (distance(a, den.x, den.z) < m::k(1.5) || m::range(centre(a), denCentre) < m::k(2.57)) return fail("Оставьте свободный проход к берлоге");
    }
    Real lo = m::num(1000000), hi = -m::num(1000000);
    for (int i : {-1, 0, 1}) for (int j2 : {-2, -1, 0, 1, 2}) {
        const P p = point(centre(a), a.yaw, depth(kind) * m::num(i), w * m::ratio(j2, 2));
        if (q.bank(p.x, p.z) < m::k(.16)) return fail("Край постройки попадает в воду");
        const Real y = q.ground(p.x, p.z);
        lo = m::min(lo, y); hi = m::max(hi, y);
        if (q.natural(p.x, p.z) < m::k(.21)) return fail("Мешает дерево, камень или валежник");
        for (const auto& [f, r] : bodyShape())
            if (m::range(point(me, bear.yaw, m::k(f)), p) < m::k(r) + m::k(.17)) return fail("Отодвиньте постройку от медведя");
    }
    if (hi - lo > (kind == kBed ? m::k(.3) : m::k(.59))) return fail("Слишком крутой склон");
    const auto entry = entrance(q, lots, a);
    if (!entry) return fail("Нужен подход с одной из сторон");
    a.workX = (*entry)[0]; a.workZ = (*entry)[1]; a.workYaw = (*entry)[2];
    a.progress = Real{}; a.paid = false;
    return c;
}

// den.js gap(a, b): the signed turn from b to a, in (-pi, pi].
inline Real gap(Real a, Real b) { return m::atan2r(m::sinr(a - b), m::cosr(a - b)); }

// The short walk to the work spot of a site (den.js approach(world, p, work, work)): the bear slides and turns from
// where it stands onto the entrance, unless the swept body would brush a tree, a rock, a log or a finished building.
struct Path {
    Real x{}, z{}, endX{}, endZ{}, yaw{}, angle{}, duration{}, elapsed{};
};
inline std::optional<Path> approach(const SiteQuery& q, const std::vector<Lot>& lots, Bear p, P target, Real siteYaw) {
    const Real start = p.yaw, angle = gap(siteYaw, start);
    const Real length = m::hypot(target.x - p.x, target.z - p.z);
    const int64_t steps = std::max<int64_t>(12, -m::floor(-length / m::k(.16)));
    for (int64_t i = 0; i <= steps; ++i) {
        const Real t = m::ratio(i, steps), u = m::mix(p.x, target.x, t), v = m::mix(p.z, target.z, t), a = start + angle * t;
        for (const auto& [f, r] : bodyShape()) {
            const Real cx = u + m::k(f) * m::cosr(a), cz = v - m::k(f) * m::sinr(a), limit = m::k(r) - m::k(.005);
            if (q.clearance(cx, cz) < limit) return std::nullopt;
            for (const auto& o : lots)  // world.setStructures: finished buildings except beds
                if (o.progress >= 1_fx && o.kind != kBed && distance(o, cx, cz) < limit) return std::nullopt;
        }
    }
    Path path{p.x, p.z, target.x, target.z, start, angle, m::max(m::max(m::k(.27), m::abs(angle) * m::k(.39)), length / m::k(.93)), Real{}};
    return path;
}

// The lot of `lots` that a removal aimed at (x, z) picks, or the reason it can't (building.js blueprint 'remove').
struct Removal { int index = -1; std::string error; };
inline Removal pickRemoval(Bear bear, const std::vector<Lot>& lots, Real x, Real z) {
    Removal r;
    for (size_t i = 0; i < lots.size(); ++i) if (distance(lots[i], x, z) < m::k(.43)) { r.index = int(i); break; }
    if (r.index < 0) r.error = "Укажите постройку на земле";
    else if (m::range(centre(lots[size_t(r.index)]), {bear.x, bear.z}) > m::k(kReach)) r.error = "Подойдите ближе к постройке";
    else if (lots[size_t(r.index)].food > Real{}) r.error = "Сначала заберите еду из тайника";
    return r;
}

// Remaining cost of an order (building.js remaining).
inline Stock remaining(const Lot& a) {
    Stock out{};
    for (int i = 0; i < kResources; ++i) out[size_t(i)] = a.paid ? 0 : types()[size_t(a.kind)].cost[size_t(i)] - a.delivered[size_t(i)];
    return out;
}
// Can the stock pay `need` in full? Uses the engine package's resource check (same answer for preview and command).
inline aiverse::lib::gameplay::Decision affordable(const Stock& stock, const Stock& need) {
    std::array<aiverse::lib::gameplay::Cost, kResources> costs{};
    for (int i = 0; i < kResources; ++i) costs[size_t(i)] = {i, need[size_t(i)]};
    return aiverse::lib::gameplay::checkCosts(std::span<const aiverse::lib::gameplay::Cost>(costs), [&](int64_t id) { return stock[size_t(id)]; });
}
// Materials that come back when a lot is taken down (building.js commit, remove): everything paid or delivered.
inline Stock refundOf(const Lot& a) {
    Stock out{};
    for (int i = 0; i < kResources; ++i)
        out[size_t(i)] = aiverse::lib::gameplay::refund(a.paid ? types()[size_t(a.kind)].cost[size_t(i)] : a.delivered[size_t(i)], 1000);
    return out;
}

// One supply node (building.js supplies): logs, branches or grass on a 7 m cell.
struct Node { int64_t cx = 0, cz = 0; int kind = 0; Real x{}, z{}, yaw{}; };
inline int64_t cellId(int64_t cx, int64_t cz) { return (cx << 32) ^ (cz & 0xffffffffll); }
inline std::vector<Node> supplies(const SiteQuery& q, P bear, const std::vector<int64_t>& used, int radius = 2) {
    std::vector<Node> nodes;
    const int64_t i0 = m::floor(bear.x / 7_fx), j0 = m::floor(bear.z / 7_fx);
    for (int64_t x = i0 - radius; x <= i0 + radius; ++x)
        for (int64_t z = j0 - radius; z <= j0 + radius; ++z) {
            if (std::find(used.begin(), used.end(), cellId(x, z)) != used.end()) continue;
            terrain::Random rand(terrain::hash(x, z, 359));
            const int kind = int(((x + 2 * z) % 3 + 3) % 3);
            for (int k = 0; k < 14; ++k) {
                Node n{x, z, kind, 7_fx * (m::num(x) + m::k(.08) + m::k(.84) * rand.next()), 7_fx * (m::num(z) + m::k(.08) + m::k(.84) * rand.next()), {}};
                if (q.bank(n.x, n.z) < m::k(.4) || q.clearance(n.x, n.z) < m::k(.7)) continue;
                n.yaw = rand.next() * m::pi();
                nodes.push_back(n);
                break;
            }
        }
    std::stable_sort(nodes.begin(), nodes.end(), [&](const Node& a, const Node& b) { return m::range({a.x, a.z}, bear) < m::range({b.x, b.z}, bear); });
    return nodes;
}
inline constexpr std::array<int64_t, kResources> kGatherYield{2, 4, 4};

}  // namespace taiga::build
