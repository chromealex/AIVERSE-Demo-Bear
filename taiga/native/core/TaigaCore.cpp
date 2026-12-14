// taiga_core: stage 1 of the AIVERSE port. Spawns the forest as entities, moves the bear exactly like the three.js game
// (the port of player() of docs/world.js in taiga::BearMotion on the bear entity) and keeps the terrain resource.
//   - DirectControl keeps reading the stick (InputFlow); its own hero movement is switched off (kHookSpeed x0). The
//     stick is turned back into the original controls: forward / turn (tank steering), Shift = run.
//   - Each sim tick runs the original controller at 60 frames per second (step(1/60) = 2 substeps of 1/120).
//   - The bear's Transform / Unit::facing / AuthoredPose (height, tilt) are written from the controller every tick;
//     a Transform moved by another module since the last tick (a push, a hit) is taken over by the controller.
//   - Forest: when a patch (16 m) of the seeded world is generated (the bear comes within kSpawnPatches of it, or a
//     collision query reaches it) each of its trees, rocks and logs becomes an entity (Components.h): a unit of its
//     forest type with AuthoredPose and the engine's ColliderShape, drawn and hashed by the engine. A broken trunk turns
//     its entity into a stump entity, a landed trunk becomes a log entity.
//   - Saves: the entities and taiga::BearMotion are persistent. After a load the bear's obstacle index is rebuilt from
//     the generator (exact world.js blocks) and the entities: stumps by type and position, felled trunks from the
//     NativeState array "fallen" (entity, tree x, z, fall direction dx, dz as bit patterns, in landing order: the
//     engine's fixed-point Transform cannot hold world.js doubles). The controller continues from its record, bit exact.
#include "TaigaWorld.h"
#include "engine/game/ColliderShape.h"
#include "engine/game/Components.h"
#include "engine/game/DirectControl.h"
#include "engine/sim/CommonComponents.h"
#include <cmath>
#include <algorithm>
#include <bit>
#include <memory>
#include <stdexcept>

namespace {
using namespace aiverse;
using namespace aiverse::game;
using taiga::geo::Kind;

constexpr const char* kTypes[] = {"pine_young", "pine", "pine_tall", "birch", "rock", "boulder", "log", "stump"};
enum BodyType { kPineYoung, kPine, kPineTall, kBirch, kRock, kBoulder, kLog, kStump, kBodyTypes };
constexpr int kSpawnPatches = 4;   // patches (16 m) around the bear's patch whose objects exist as entities
// model sizes of tools/aiverse/make_models.py
constexpr double kTreeH[] = {7, 14, 22, 13}, kRockR = .55, kRockH = .57, kBoulderR = 1.3, kBoulderH = 1.45, kLogHalf = 1.6, kLogR = .24;
constexpr double kDeg = 180 / taiga::geo::kPi;

taiga::bear::Input controls(const direct_control::Input& in, double stickYaw, double frozen) {
    taiga::bear::Input out;
    out.run = in.fire;
    double forward = 0, turn = 0;
    if (in.moveMag > 0) {
        // DirectControls::compose turned the screen stick (+y down) into a world direction with the camera yaw.
        const double a = in.moveAngle / 65536.0 * 2 * taiga::geo::kPi, mag = in.moveMag / 1000.0;
        const double wx = std::sin(a), wz = std::cos(a), s = std::sin(stickYaw), c = std::cos(stickYaw);
        const double sx = c * wx - s * wz, sy = s * wx + c * wz;
        forward = -sy; turn = -sx;
        // keys come normalised (W + A = 0.71, 0.71): back onto the square of the original controls
        const double m = std::max(std::abs(forward), std::abs(turn));
        if (m > 1e-6) { forward = forward / m * mag; turn = turn / m * mag; }
        if (std::abs(forward) < 1e-3) forward = 0;
        if (std::abs(turn) < 1e-3) turn = 0;
    }
    if (out.run && forward == 0) forward = 1;   // main.js read(): Shift alone runs ahead
    out.forward = std::clamp(forward, -1.0, 1.0); out.turn = std::clamp(turn, -1.0, 1.0);
    if (frozen) out = {};
    return out;
}

class TaigaCore final : public NativeModule {
public:
    uint32_t hooks() const override { return kHookSpeed; }

    void setup(GameCore& game, Simulation& sim, NativeState& state, const Json& config) const override {
        const std::string bear = config.getStr("bear", "bear");
        if (game.rules().findType(bear) < 0) throw std::runtime_error("native module 'taiga_core': unknown bear type '" + bear + "'");
        state.values["bearType"] = game.rules().findType(bear);
        for (int i = 0; i < kBodyTypes; i++) {
            const int t = game.rules().findType(kTypes[i]);
            if (t < 0) throw std::runtime_error(std::string("native module 'taiga_core': unknown type '") + kTypes[i] + "'");
            state.values[std::string("type_") + kTypes[i]] = t;
        }
        state.values["stickYaw"] = q16(config.getFx("stickYaw", Real{}));   // degrees: game.json topDown.camera.yaw
        state.values[taiga::kStateBear] = int64_t(kNullEntity.packed());
        state.values["tick"] = -1;
        // the bear's AuthoredPose (height, tilt) and the forest's are added at run time: saves must carry them
        // (GameCore registers the component only for maps that author poses)
        PersistentEcsRegistry::ComponentValue probe;
        if (!sim.persistentEcs().componentDefault("game.authored_pose", probe))
            sim.registerPersistentComponent<AuthoredPose>("game.authored_pose", 1);
        registerColliderShape(sim);
        if (!sim.persistentEcs().componentDefault("taiga.bear_motion", probe))
            sim.registerPersistentComponent<taiga::BearMotion>("taiga.bear_motion", 1);
    }

    static uint64_t bits(double v) { return std::bit_cast<uint64_t>(v); }
    static double unbits(int64_t v) { return std::bit_cast<double>(uint64_t(v)); }
    static std::pair<int64_t, int64_t> posKey(double mapX, double mapZ) { return {std::llround(mapX * 64), std::llround(mapZ * 64)}; }

    // The terrain resource. After a load (or in a fresh simulation from a save) its obstacle index no longer matches the
    // entities: it is rebuilt (Forest::rebuild) in the tick.
    static taiga::Terrain& terrain(Simulation& sim, const NativeState& state, bool& fresh) {
        auto* h = sim.world().resource<taiga::TerrainHandle>();
        if (!h) h = &sim.world().setResource<taiga::TerrainHandle>(taiga::TerrainHandle{});
        const int64_t tick = state.values.count("tick") ? state.values.at("tick") : -1;
        fresh = false;
        if (h->t && h->t->stamp == tick) return *h->t;
        // a controller still pointing into the old index continues from its record
        sim.world().each<taiga::BearMotion>([&](Entity, taiga::BearMotion& m) { if (m.pending.empty() && m.placed) m.pending = m.ctl.save(); });
        h->t = std::make_shared<taiga::Terrain>();
        h->t->stamp = tick;
        fresh = true;
        return *h->t;
    }

    // Entities of the forest objects (Components.h), posed like world.js: base height of the block, size from the block.
    struct Forest {
        GameCore& game; Simulation& sim; NativeState& state; taiga::Terrain& terrain;
        uint16_t type(int i) const { return uint16_t(state.values.at(std::string("type_") + kTypes[i])); }
        bool forest(uint16_t t) const { for (int i = 0; i < kBodyTypes; i++) if (type(i) == t) return true; return false; }
        Entity put(int t, double x, double y, double z, double fx, double fz, double sx, double sy, double sz, double rotZ = 0) {
            const double mx = taiga::toMapX(x), mz = taiga::toMapZ(z);
            if (mx < 1 || mz < 1 || mx > taiga::kMapSize - 1 || mz > taiga::kMapSize - 1) return kNullEntity;   // off the map
            const Entity e = game.spawn(sim, type(t), 0, Vec3{taiga::real(mx), taiga::real(y), taiga::real(mz)});
            auto& w = sim.world();
            auto& tr = w.get<Transform>(e);
            tr.pos.y = taiga::real(y); tr.prevPos = tr.pos;
            tr.yaw = taiga::real(std::atan2(fx, fz) / (2 * taiga::geo::kPi));
            w.get<Unit>(e).facing = Vec3{taiga::real(fx), Real{}, taiga::real(fz)};
            AuthoredPose pose;
            pose.hasY = true; pose.y = taiga::real(y); pose.rotZ = taiga::real(rotZ);
            pose.scale = Vec3{taiga::real(sx), taiga::real(sy), taiga::real(sz)};
            w.add<AuthoredPose>(e, pose);
            return e;
        }
        Entity spawn(const taiga::geo::Block& ob) {
            const Entity e = pose(ob);
            if (e == kNullEntity) return e;
            ColliderShape c;   // the block's collision shape for other modules (the bear uses the exact block)
            c.radius = taiga::real(ob.r);
            c.height = taiga::real(ob.h);
            if (ob.kind == Kind::Log) {
                c.kind = ColliderShape::Capsule;
                c.halfLength = taiga::real(ob.half);
                c.dir = Vec2{taiga::real(ob.dx), taiga::real(ob.dz)};
            }
            sim.world().add<ColliderShape>(e, c);
            return e;
        }
        Entity pose(const taiga::geo::Block& ob) {
            const double a = std::fmod(std::abs(ob.x * 12.9898 + ob.z * 78.233), 6.2831853);   // so identical models don't line up
            switch (ob.kind) {
            case Kind::Tree: {
                const int t = ob.birch ? kBirch : ob.h > 17 ? kPineTall : ob.h > 11 ? kPine : kPineYoung;
                const double k = ob.h / kTreeH[t == kBirch ? 3 : t == kPineTall ? 2 : t == kPine ? 1 : 0];
                return put(t, ob.x, ob.y, ob.z, std::cos(a), std::sin(a), k, k, k);
            }
            case Kind::Rock: {
                const bool big = ob.r > .9;
                const double r = ob.r / (big ? kBoulderR : kRockR), h = ob.h / (big ? kBoulderH : kRockH);
                return put(big ? kBoulder : kRock, ob.x, ob.y, ob.z, std::cos(a), std::sin(a), r, h, r);
            }
            case Kind::Log:   // the model lies along its +x, centred on its axis
                if (ob.fallen)
                    return put(kLog, ob.x, terrain.world.ground(ob.x, ob.z) + ob.r * .83, ob.z, -ob.dz, ob.dx, ob.half / kLogHalf, ob.r / kLogR, ob.r / kLogR);
                return put(kLog, ob.x, (ob.y1 + ob.y2) * .5 + ob.r * .83, ob.z, -ob.dz, ob.dx, ob.half / kLogHalf, ob.r / kLogR, ob.r / kLogR,
                           std::atan2(ob.y2 - ob.y1, 2 * ob.half) * kDeg);
            case Kind::Stump: return put(kStump, ob.x, ob.y, ob.z, 1, 0, ob.r / .2, 1, ob.r / .2);
            default: return kNullEntity;
            }
        }
        // a generated patch: each object becomes an entity, or finds its entity after a load
        void spawned(int, int, std::vector<taiga::geo::Block*>& blocks) {
            for (auto* ob : blocks) {
                if (auto it = terrain.byPos.find(posKey(taiga::toMapX(ob->x), taiga::toMapZ(ob->z))); it != terrain.byPos.end()) {
                    ob->id = it->second;
                    terrain.byPos.erase(it);
                    continue;
                }
                const Entity e = spawn(*ob);
                if (e != kNullEntity) ob->id = e.packed();
            }
        }
        void broken(const taiga::geo::Block& tree, taiga::geo::Block& stump) {
            auto& w = sim.world();
            const Entity old = Entity::fromPacked(tree.id);
            if (!tree.id || !w.alive(old)) return;   // off the map: no entity
            w.destroy(old);
            const Entity e = spawn(stump);
            if (e != kNullEntity) stump.id = e.packed();
        }
        void landed(taiga::geo::Block& log) {
            const Entity e = spawn(log);
            if (e == kNullEntity) return;
            log.id = e.packed();
            auto& rec = state.arrays["fallen"];
            for (double d : {log.baseX, log.baseZ, log.dx, log.dz}) rec.push_back(int64_t(bits(d)));
            rec.insert(rec.end() - 4, int64_t(e.packed()));
        }
        // After a load: index the stumps and felled trunks of the entities (generated objects link up as their patches
        // are generated, Forest::spawned).
        void rebuild() {
            auto& w = sim.world();
            auto& world = terrain.world;
            std::vector<Entity> stumps;
            w.each<Unit, Transform>([&](Entity e, Unit& u, Transform& t) {
                if (!forest(u.type)) return;
                terrain.byPos[posKey(t.pos.x.toDouble(), t.pos.z.toDouble())] = e.packed();
                if (u.type == type(kStump)) stumps.push_back(e);
            });
            const auto& rec = state.arrays["fallen"];
            for (const Entity e : stumps) {
                const auto& t = w.get<Transform>(e);
                const double x = taiga::toWorldX(t.pos.x.toDouble()), z = taiga::toWorldZ(t.pos.z.toDouble());
                const auto& patch = world.patch(int(std::floor(x / taiga::geo::kSpan)), int(std::floor(z / taiga::geo::kSpan)));
                for (const auto& ob : patch.blocks)
                    if (ob->kind == Kind::Tree && std::abs(ob->x - x) < 2e-3 && std::abs(ob->z - z) < 2e-3) {
                        auto stump = taiga::geo::World::makeStump(*ob);
                        stump.id = e.packed();
                        world.adoptStump(stump);
                        break;
                    }
            }
            for (size_t k = 0; k + 5 <= rec.size(); k += 5) {
                const Entity e = Entity::fromPacked(uint64_t(rec[k]));
                if (!w.alive(e)) continue;
                const double x = unbits(rec[k + 1]), z = unbits(rec[k + 2]);
                const taiga::geo::Block* tree = world.find(Kind::Tree, x, z);
                if (!tree) continue;
                auto log = world.makeFallen(x, z, unbits(rec[k + 3]), unbits(rec[k + 4]), tree->width, tree->h);
                log.id = e.packed();
                world.adoptFallen(log);
                const auto& t = w.get<Transform>(e);
                terrain.byPos.erase(posKey(t.pos.x.toDouble(), t.pos.z.toDouble()));   // not a generated object
            }
        }
    };

    // the game's keys (TaigaWorld.h kKeys): raise the mailbox of the pressed one
    void command(GameCore& game, Simulation& sim, NativeState&, const Command& c) const override {
        if (c.player != 1 || c.param < 0 || c.param >= taiga::kKeyCount) return;
        game.setVar(sim, taiga::keyVar(taiga::kKeys[c.param]), Real::fromInt(1));
    }

    void unitSpeed(GameCore&, Simulation&, const NativeState& state, Entity e, Real&, Real& mul) const override {
        if (e == Entity::fromPacked(uint64_t(state.values.at(taiga::kStateBear)))) mul = Real{};   // taiga_core moves it
    }

    void tick(GameCore& game, Simulation& sim, NativeState& state) const override {
        auto& v = state.values;
        bool fresh = false;
        taiga::Terrain& tr = terrain(sim, state, fresh);
        auto& w = tr.world;
        Forest forest{game, sim, state, tr};
        w.hooks.spawned = [&](int i, int j, std::vector<taiga::geo::Block*>& b) { forest.spawned(i, j, b); };
        w.hooks.broken = [&](const taiga::geo::Block& tree, taiga::geo::Block& stump) { forest.broken(tree, stump); };
        w.hooks.landed = [&](taiga::geo::Block& log) { forest.landed(log); };
        struct Unhook { taiga::geo::World& w; ~Unhook() { w.hooks = {}; } } unhook{w};
        if (fresh) forest.rebuild();
        // the world state other modules drive
        w.surge = taiga::var(game, sim, taiga::kVarSurge);
        w.setFrost(taiga::var(game, sim, taiga::kVarCold), taiga::var(game, sim, taiga::kVarSnow));
        v["tick"] = int64_t(sim.tick());
        tr.stamp = v["tick"];

        Entity bear = Entity::fromPacked(uint64_t(v.at(taiga::kStateBear)));
        if (bear == kNullEntity || !sim.world().alive(bear)) {
            const auto units = game.unitsOf(sim, 1, int(v.at("bearType")));
            bear = units.empty() ? kNullEntity : units.front();
            v[taiga::kStateBear] = int64_t(bear.packed());
        }
        if (bear == kNullEntity) return;
        auto* t = sim.world().tryGet<Transform>(bear);
        auto* unit = sim.world().tryGet<Unit>(bear);
        if (!t || !unit) return;
        auto& m = sim.world().has<taiga::BearMotion>(bear) ? sim.world().get<taiga::BearMotion>(bear) : sim.world().add<taiga::BearMotion>(bear);
        auto& c = m.ctl;
        if (!m.pending.empty()) {
            std::vector<double> rec = std::move(m.pending);
            m.pending.clear();
            if (!c.load(w, rec)) m.placed = false;
        }
        const double mx = t->pos.x.toDouble(), mz = t->pos.z.toDouble(), myaw = t->yaw.toDouble();
        if (!m.placed) {
            c.place(w, taiga::toWorldX(mx), taiga::toWorldZ(mz), 0);   // player(): yaw 0, height of the ground
            c.p.y = w.ground(c.p.x, c.p.z);
            m.placed = true;
        } else {
            if (std::abs(mx - m.lastX) > 1e-3 || std::abs(mz - m.lastZ) > 1e-3) { c.p.x = taiga::toWorldX(mx); c.p.z = taiga::toWorldZ(mz); }   // moved by another module
            if (std::abs(myaw - m.lastYaw) > 1e-4) c.p.yaw = taiga::turnsToYaw(myaw);
        }
        // the forest around the bear exists as entities
        const int pi = int(std::floor(c.p.x / taiga::geo::kSpan)), pj = int(std::floor(c.p.z / taiga::geo::kSpan));
        for (int i = pi - kSpawnPatches; i <= pi + kSpawnPatches; i++)
            for (int j = pj - kSpawnPatches; j <= pj + kSpawnPatches; j++) w.patch(i, j);

        c.p.working = taiga::var(game, sim, taiga::kVarWorking) != 0;
        c.p.signal = taiga::var(game, sim, taiga::kVarSignal) != 0;
        c.p.oldAge = taiga::var(game, sim, taiga::kVarOldAge);
        c.p.swimming = taiga::var(game, sim, taiga::kVarSwimming);
        const bool frozen = taiga::var(game, sim, taiga::kVarHunting) != 0 || taiga::var(game, sim, taiga::kVarGesture) != 0 ||
                            taiga::var(game, sim, taiga::kVarMeal) > .32 || taiga::var(game, sim, taiga::kVarBusy) != 0;
        const bool planning = taiga::var(game, sim, taiga::kVarPlanning) != 0;   // main.js: the bear waits
        direct_control::Input stick;
        if (auto* st = sim.world().resource<DirectControlStore>(); st && st->pilots.size() > 1) stick = st->pilots[1].input;
        const auto input = controls(stick, fromQ16(v.at("stickYaw")).toDouble() * taiga::geo::kPi / 180, frozen);
        const int frames = std::max(1, int(std::lround(60.0 / sim.tickRate())));
        if (!planning)
            for (int i = 0; i < frames; i++) c.step(w, 1 / 60.0, input);

        // write the pose
        const auto& p = c.p;
        const double nx = taiga::toMapX(p.x), nz = taiga::toMapZ(p.z);
        t = &sim.world().get<Transform>(bear);   // spawning forest entities may have moved the component
        unit = &sim.world().get<Unit>(bear);
        t->prevPos = t->pos;
        t->pos = Vec3{taiga::real(nx), taiga::real(p.y), taiga::real(nz)};
        t->yaw = taiga::real(taiga::yawToTurns(p.yaw));
        unit->facing = Vec3{taiga::real(std::cos(p.yaw)), Real{}, taiga::real(-std::sin(p.yaw))};
        auto& pose = sim.world().has<AuthoredPose>(bear) ? sim.world().get<AuthoredPose>(bear) : sim.world().add<AuthoredPose>(bear);
        pose.hasY = true; pose.y = taiga::real(p.y);
        pose.rotX = taiga::real(-p.tilt * 180 / taiga::geo::kPi);   // nose up while rearing on a trunk
        pose.rotZ = Real{};
        auto& mm = sim.world().get<taiga::BearMotion>(bear);
        mm.lastX = t->pos.x.toDouble(); mm.lastZ = t->pos.z.toDouble(); mm.lastYaw = t->yaw.toDouble();

        const int climb = p.hasClimb ? (p.climb.tree ? 1 : p.climb.jump ? 3 : 2) : 0;
        game.setVar(sim, taiga::kVarClimb, Real::fromInt(climb));
        if (climb) {
            game.setVar(sim, taiga::kVarClimbX, taiga::real(taiga::toMapX(p.climb.ob->x)));
            game.setVar(sim, taiga::kVarClimbZ, taiga::real(taiga::toMapZ(p.climb.ob->z)));
            game.setVar(sim, taiga::kVarClimbR, taiga::real(p.climb.ob->r));
            game.setVar(sim, taiga::kVarClimbRise, taiga::real(p.climb.tree ? p.climb.rise : 0));
        }
        game.setVar(sim, taiga::kVarBearY, taiga::real(p.y));
        game.setVar(sim, taiga::kVarBearSpeed, taiga::real(p.speed));
        game.setVar(sim, taiga::kVarBearRun, taiga::real(p.run));
        game.setVar(sim, taiga::kVarSnaps, Real::fromInt(p.snaps));
        if (sim.tick() % sim.tickRate() == 0) {
            game.setVar(sim, taiga::kVarBearX, taiga::real(p.x));
            game.setVar(sim, taiga::kVarBearZ, taiga::real(p.z));
        }
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaCore() { return std::make_unique<TaigaCore>(); }
