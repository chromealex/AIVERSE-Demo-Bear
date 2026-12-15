// Where the camp lives in the simulation (ECS). The queue logic (Settlement.h, Village.h, Planning.h) works on a plain
// Settlement value for one tick; load() builds it from the World and store() writes it back:
//   - every lot (site or finished building) is an entity of its rules type: Unit, Transform, Owner (player 1), the
//     engine's Construction {progress} while unfinished, and taiga::build::LotData (the exact capsule of the original:
//     finished non-bed lots are the bear's obstacles through taiga_core's derived index, TaigaConstruction syncStructures);
//   - the player's stock is the engine's player economy (rules "resources": logs, branches, grass);
//   - the family camp is an entity of type "camp": Transform, engine Inventory (the communal stock), CampData;
//   - the bear's work (job, planning panel, gathered cells) is taiga::build::BuilderData on the bear entity;
//   - supply nodes are entities of the supply_* types with the engine's ResourceStock and SupplyData.
// Registered as persistent components in setup (saved, hashed, rolled back with the World).
#pragma once
#include "Components.h"
#include "Settlement.h"
#include "../core/TaigaWorld.h"
#include "../shared/TaigaSite.h"
#include "engine/core/Archive.h"
#include "engine/game/ColliderShape.h"
#include "engine/game/Components.h"
#include "engine/game/GameCore.h"
#include "engine/game/GameState.h"
#include "engine/sim/CommonComponents.h"
#include <algorithm>

namespace taiga::build {

// A lot of the build queue (building.js site / structure) on its entity.
struct LotData {
    int64_t order = 0;                 // position in the queue (the original's array order)
    int32_t kind = 0;
    aiverse::Real x{}, z{}, y{}, yaw{}; // the original's world metres and radians (Transform holds the map pose)
    bool paid = false;
    int64_t delivered[kResources] = {};
    aiverse::Real workX{}, workZ{}, workYaw{}, food{};
    bool shared = false, blocked = false;
};
inline void io(aiverse::Archive& a, LotData& v) {
    a(v.order, v.kind, v.x, v.z, v.y, v.yaw, v.paid, v.delivered, v.workX, v.workZ, v.workYaw, v.food, v.shared, v.blocked);
}

// The bear's part of the camp: its job, the planning panel and what it gathered this year.
struct BuilderData {
    int64_t year = 0;
    int32_t focus = -1, seek = -1, job = 0, jobLot = -1, jobKind = 0;
    int64_t jobCell = 0;
    aiverse::Real jobElapsed{}, overflowSeen{}, jobAngle{};
    bool walking = false;
    aiverse::Real path[8] = {};
    bool plan = false;
    int32_t planKind = 1;
    aiverse::Real aimX{}, aimZ{}, aimYaw{};
    std::vector<int64_t> used;
    // the module's bookkeeping of the bear
    bool labor = false;                // taiga_labor arrived: handled in the tick
    bool pinned = false;               // where a job / the panel holds the bear
    aiverse::Real pinX{}, pinZ{}, pinYaw{};
    int64_t townPresses = 0;           // M presses (the view toggles the camp overview on a change)
    int64_t nodesCell = INT64_MIN;     // the 7 m cell the supply nodes were made for
    bool nodesDirty = true;
    bool working = false;              // last BearHold::working written (stage 2 writes it for the den job)
    int32_t modal = 0;                 // the view's modal screen (ui_mode): 0 none, 1 field book, 2 camp overview
    // inboxes, consumed by taiga_construction each tick
    uint32_t keys = 0;                 // bits of the module command params pressed since the last tick (G 0, V 1, M 2, B 3)
    int64_t stockAdd[kResources] = {}; // materials sent to the camp (expedition rewards, taiga_journeys)
    int64_t hintHash = 0, hintTick = 0;
    bool hudTarget = false;
    aiverse::Real hudX{}, hudZ{};
    std::vector<int64_t> legacy;       // words of the three.js save on their way in (legacy_chunk)
    bool legacyDone = false;
};
inline void io(aiverse::Archive& a, BuilderData& v) {
    a(v.year, v.focus, v.seek, v.job, v.jobLot, v.jobKind, v.jobCell, v.jobElapsed, v.overflowSeen, v.jobAngle, v.walking, v.path,
      v.plan, v.planKind, v.aimX, v.aimZ, v.aimYaw, v.used, v.labor, v.pinned, v.pinX, v.pinZ, v.pinYaw, v.townPresses,
      v.nodesCell, v.nodesDirty, v.working, v.modal, v.keys, v.stockAdd, v.hintHash, v.hintTick, v.hudTarget, v.hudX, v.hudZ, v.legacy, v.legacyDone);
}

// The family camp (village.js `v`) on the camp entity; its communal stock is the entity's engine Inventory.
struct CampData {
    aiverse::Real x{}, z{}, yaw{};     // world metres / radians (the camp centre of the original)
    int32_t next = 0;              // (enabled: the public taiga::stage4::Village on the same entity)
    aiverse::Real nextScan{}, nextPlot{};
    int64_t lastYear = -1;
    std::vector<Node> forest;
    Worker crew[kWorkers];
};
inline void io(aiverse::Archive& a, Node& n) { a(n.cx, n.cz, n.kind, n.x, n.z, n.yaw); }
inline void io(aiverse::Archive& a, Worker& w) {
    a(w.hasNode, w.node, w.nodeYear, w.haul, w.harvest, w.deadline, w.task, w.tx, w.tz, w.fx, w.fz, w.face);
}
inline void io(aiverse::Archive& a, CampData& v) {
    a(v.x, v.z, v.yaw, v.next, v.nextScan, v.nextPlot, v.lastYear, v.forest, v.crew);
}

// A supply node (building.js supplies()) on its entity: which 7 m cell made it.
struct SupplyData { int64_t cell = 0; int32_t kind = 0; };
inline void io(aiverse::Archive& a, SupplyData& v) { a(v.cell, v.kind); }

inline constexpr const char* kResourceIds[kResources] = {"logs", "branches", "grass"};
inline constexpr const char* kSupplyTypes[kResources] = {"supply_logs", "supply_branches", "supply_grass"};
inline constexpr uint8_t kPlayer = 1;

inline void registerComponents(aiverse::Simulation& sim) {
    aiverse::game::registerColliderShape(sim);
    sim.registerPersistentComponent<LotData>("taiga.construction.lot", 1);
    sim.registerPersistentComponent<BuilderData>("taiga.construction.builder", 1);
    sim.registerPersistentComponent<CampData>("taiga.construction.camp", 1);
    sim.registerPersistentComponent<SupplyData>("taiga.construction.supply", 1);
    taiga::stage4::registerCamp(sim);
}

// Rules resource index of each of the camp's resources (-1 when the rules lack it).
inline std::array<int, kResources> resourceIndex(aiverse::game::GameCore& game) {
    std::array<int, kResources> r{-1, -1, -1};
    const auto& list = game.rules().resources;
    for (int k = 0; k < kResources; ++k)
        for (size_t i = 0; i < list.size(); ++i) if (list[i].id == kResourceIds[k]) r[size_t(k)] = int(i);
    return r;
}

// The entity of type `type` that carries component T (the first in entity order), or null.
template <class T> aiverse::Entity first(aiverse::World& w) {
    aiverse::Entity found = aiverse::kNullEntity;
    w.each<T>([&](aiverse::Entity e, T&) { if (found == aiverse::kNullEntity || e.index < found.index) found = e; });
    return found;
}

// Removes an entity of the camp (lot, node, camp) without death effects.
inline void discard(aiverse::game::GameCore& game, aiverse::Simulation& sim, aiverse::Entity e) {
    auto& w = sim.world();
    if (!w.alive(e)) return;
    if (auto* fp = w.tryGet<aiverse::game::Footprint>(e)) {
        game.state(sim).grid.block(fp->x, fp->y, fp->w, fp->h, -1);
        w.remove<aiverse::game::Footprint>(e);
    }
    if (auto* u = w.tryGet<aiverse::game::Unit>(e)) { u->flags |= aiverse::game::kUnitSilent; u->hp = aiverse::Real{}; }
}

inline aiverse::Entity spawnAt(aiverse::game::GameCore& game, aiverse::Simulation& sim, const site::Frame& f, const char* type,
                               aiverse::Real x, aiverse::Real z, aiverse::Real yaw, bool underConstruction = false) {
    using namespace aiverse;
    const int id = game.rules().findType(type);
    if (id < 0) return kNullEntity;
    Vec3 at = f.toMap(x, z);
    at.y = game.groundHeight(sim, at);
    const Entity e = game.spawn(sim, uint16_t(id), kPlayer, at, underConstruction);
    if (e == kNullEntity) return e;
    const Real turns = m::engineYawFromRadians(yaw);
    if (auto* t = sim.world().tryGet<Transform>(e)) { t->yaw = turns; t->prevPos = t->pos; }
    if (auto* u = sim.world().tryGet<game::Unit>(e)) u->facing = {fxSinTurns(turns), Real{}, fxCosTurns(turns)};
    return e;
}

// ---- World -> Settlement
inline Settlement load(aiverse::game::GameCore& game, aiverse::Simulation& sim, aiverse::Entity bear) {
    using namespace aiverse;
    auto& w = sim.world();
    Settlement s;
    // stock: the player economy
    const auto res = resourceIndex(game);
    // the player's economy: PlayerEconomy on the player's seat entity (engine sideEconomy)
    if (kPlayer < aiverse::sideEconomySlots(w)) {
        const auto& eco = aiverse::sideEconomy(static_cast<const aiverse::World&>(w), kPlayer);
        for (int k = 0; k < kResources; ++k)
            if (res[size_t(k)] >= 0 && size_t(res[size_t(k)]) < eco.stock.size()) s.stock[size_t(k)] = eco.stock[size_t(res[size_t(k)])].floorInt();
    }
    // lots in queue order
    std::vector<std::pair<int64_t, Lot>> lots;
    w.each<LotData, game::Unit>([&](Entity e, LotData& d, game::Unit& u) {
        if (u.hp <= Real{}) return;
        Lot a;
        a.kind = d.kind; a.x = d.x; a.z = d.z; a.y = d.y; a.yaw = d.yaw;
        const auto* c = w.tryGet<game::Construction>(e);
        a.progress = c ? c->progress : Real::fromInt(1);
        a.paid = d.paid;
        for (int k = 0; k < kResources; ++k) a.delivered[size_t(k)] = d.delivered[k];
        a.workX = d.workX; a.workZ = d.workZ; a.workYaw = d.workYaw; a.food = d.food;
        a.shared = d.shared; a.blocked = d.blocked;
        a.entity = e.packed();
        lots.push_back({d.order, a});
    });
    std::sort(lots.begin(), lots.end(), [](const auto& l, const auto& r) { return l.first != r.first ? l.first < r.first : l.second.entity < r.second.entity; });
    for (auto& [o, a] : lots) s.lots.push_back(a);
    // the bear's work
    if (const auto* b = w.tryGet<BuilderData>(bear)) {
        s.year = b->year; s.focus = b->focus; s.seek = b->seek; s.job = Job(b->job); s.jobLot = b->jobLot; s.jobKind = b->jobKind;
        s.jobCell = b->jobCell; s.jobElapsed = b->jobElapsed; s.overflowSeen = b->overflowSeen; s.jobAngle = b->jobAngle;
        s.walking = b->walking;
        s.path = {b->path[0], b->path[1], b->path[2], b->path[3], b->path[4], b->path[5], b->path[6], b->path[7]};
        s.plan = b->plan; s.planKind = b->planKind; s.aimX = b->aimX; s.aimZ = b->aimZ; s.aimYaw = b->aimYaw;
        s.used = b->used;
    }
    // the camp
    if (const Entity c = first<CampData>(w); c != kNullEntity) {
        const auto& d = w.get<CampData>(c);
        s.village = true;
        s.villageX = d.x; s.villageZ = d.z;
        Camp& v = s.camp;
        v.yaw = d.yaw; v.next = d.next; v.nextScan = d.nextScan; v.nextPlot = d.nextPlot; v.lastYear = d.lastYear;
        v.forest = d.forest;
        if (const auto* vil = w.tryGet<taiga::stage4::Village>(c)) v.enabled = vil->enabled;
        for (int i = 0; i < kWorkers; ++i) v.crew[size_t(i)] = d.crew[i];
        if (const auto* inv = w.tryGet<game::Inventory>(c))
            for (int k = 0; k < kResources; ++k)
                if (res[size_t(k)] >= 0 && size_t(res[size_t(k)]) < inv->have.size()) v.stock[size_t(k)] = inv->have[size_t(res[size_t(k)])].floorInt();
    }
    return s;
}

// ---- Settlement -> World. Returns true when lots were spawned or removed.
inline bool store(aiverse::game::GameCore& game, aiverse::Simulation& sim, const site::Frame& f, aiverse::Entity bear, Settlement& s) {
    using namespace aiverse;
    auto& w = sim.world();
    const auto res = resourceIndex(game);
    if (kPlayer < aiverse::sideEconomySlots(w)) {
        auto& eco = aiverse::sideEconomy(w, kPlayer);
        for (int k = 0; k < kResources; ++k)
            if (res[size_t(k)] >= 0 && size_t(res[size_t(k)]) < eco.stock.size()) eco.stock[size_t(res[size_t(k)])] = Real::fromInt(s.stock[size_t(k)]);
    }
    bool changed = false;
    // lots: update the entities in place, spawn new ones, remove the dropped ones; a finished site turns into its building
    std::vector<uint64_t> keep;
    for (size_t i = 0; i < s.lots.size(); ++i) {
        Lot& a = s.lots[i];
        Entity e = a.entity ? Entity::fromPacked(a.entity) : kNullEntity;
        if (e != kNullEntity && (!w.alive(e) || !w.has<LotData>(e))) e = kNullEntity;
        const bool finished = a.progress >= Real::fromInt(1);
        if (e != kNullEntity && finished && w.has<game::Construction>(e)) {   // building.js: the site becomes the building
            auto& u = w.get<game::Unit>(e);
            u.flags &= uint16_t(~game::kUnitUnderConstruction);
            u.hp = game.rules().types[u.type].maxHp;
            w.remove<game::Construction>(e);
            sim.emit({game::kEvBuildDone, kPlayer, e, kNullEntity, u.type, w.get<Transform>(e).pos});
            changed = true;
        }
        if (e == kNullEntity) {
            e = spawnAt(game, sim, f, types()[size_t(a.kind)].id, a.x, a.z, a.yaw, !finished);
            if (e == kNullEntity) continue;
            w.add<LotData>(e);
            changed = true;
        }
        // building.js refresh: a finished building other than a bed is an obstacle, the capsule of world.js geometryOf
        if (finished && a.kind != kBed) {
            const auto& t = types()[size_t(a.kind)];
            game::ColliderShape c;
            c.kind = game::ColliderShape::Capsule;
            c.radius = m::k(t.depth);
            c.halfLength = m::max(Real{}, m::k(t.width) - m::k(t.depth));
            c.dir = Vec2{m::sinr(a.yaw), m::cosr(a.yaw)};
            c.height = m::k(t.height);
            if (auto* have = w.tryGet<game::ColliderShape>(e)) *have = c; else w.add<game::ColliderShape>(e, c);
        } else if (w.has<game::ColliderShape>(e)) {
            w.remove<game::ColliderShape>(e);
        }
        auto& d = w.get<LotData>(e);
        d.order = int64_t(i); d.kind = a.kind; d.x = a.x; d.z = a.z; d.y = a.y; d.yaw = a.yaw; d.paid = a.paid;
        for (int k = 0; k < kResources; ++k) d.delivered[k] = a.delivered[size_t(k)];
        d.workX = a.workX; d.workZ = a.workZ; d.workYaw = a.workYaw; d.food = a.food; d.shared = a.shared; d.blocked = a.blocked;
        if (auto* c = w.tryGet<game::Construction>(e)) { c->progress = a.progress; c->paid = a.paid ? Real::fromInt(1) : Real{}; }
        a.entity = e.packed();
        keep.push_back(a.entity);
    }
    std::vector<Entity> drop;
    w.each<LotData>([&](Entity e, LotData&) { if (std::find(keep.begin(), keep.end(), e.packed()) == keep.end()) drop.push_back(e); });
    for (const Entity e : drop) { w.remove<LotData>(e); discard(game, sim, e); changed = true; }
    // the bear's work
    if (bear != kNullEntity) {
        if (!w.has<BuilderData>(bear)) w.add<BuilderData>(bear);
        auto& b = w.get<BuilderData>(bear);
        b.year = s.year; b.focus = s.focus; b.seek = s.seek; b.job = int32_t(s.job); b.jobLot = s.jobLot; b.jobKind = s.jobKind;
        b.jobCell = s.jobCell; b.jobElapsed = s.jobElapsed; b.overflowSeen = s.overflowSeen; b.jobAngle = s.jobAngle; b.walking = s.walking;
        const Path& p = s.path;
        const Real row[8] = {p.x, p.z, p.endX, p.endZ, p.yaw, p.angle, p.duration, p.elapsed};
        for (int i = 0; i < 8; ++i) b.path[i] = row[i];
        b.plan = s.plan; b.planKind = s.planKind; b.aimX = s.aimX; b.aimZ = s.aimZ; b.aimYaw = s.aimYaw; b.used = s.used;
    }
    // the camp
    Entity camp = first<CampData>(w);
    if (s.village && camp == kNullEntity) {
        camp = spawnAt(game, sim, f, "camp", s.villageX, s.villageZ, s.camp.yaw);
        if (camp != kNullEntity) {
            w.add<CampData>(camp);
            w.add<taiga::stage4::Village>(camp);
            if (!w.has<game::Inventory>(camp)) {
                const size_t n = game.rules().resources.size();
                w.add<game::Inventory>(camp, game::Inventory{std::vector<Real>(n), std::vector<Real>(n), std::vector<Real>(n)});
            }
        }
    } else if (!s.village && camp != kNullEntity) {
        w.remove<CampData>(camp);
        if (w.has<taiga::stage4::Village>(camp)) w.remove<taiga::stage4::Village>(camp);
        discard(game, sim, camp);
        camp = kNullEntity;
    }
    if (camp != kNullEntity) {
        auto& d = w.get<CampData>(camp);
        const Camp& v = s.camp;
        d.x = s.villageX; d.z = s.villageZ; d.yaw = v.yaw; d.next = v.next; d.nextScan = v.nextScan;
        d.nextPlot = v.nextPlot; d.lastYear = v.lastYear; d.forest = v.forest;
        for (int i = 0; i < kWorkers; ++i) d.crew[i] = v.crew[size_t(i)];
        if (!w.has<taiga::stage4::Village>(camp)) w.add<taiga::stage4::Village>(camp);
        w.get<taiga::stage4::Village>(camp).enabled = v.enabled;
        if (auto* inv = w.tryGet<game::Inventory>(camp))
            for (int k = 0; k < kResources; ++k)
                if (res[size_t(k)] >= 0 && size_t(res[size_t(k)]) < inv->have.size()) inv->have[size_t(res[size_t(k)])] = Real::fromInt(v.stock[size_t(k)]);
    }
    return changed;
}

// The bear's component (created on first use).
inline BuilderData& builder(aiverse::Simulation& sim, aiverse::Entity bear) {
    auto& w = sim.world();
    if (!w.has<BuilderData>(bear)) w.add<BuilderData>(bear);
    return w.get<BuilderData>(bear);
}

}  // namespace taiga::build
