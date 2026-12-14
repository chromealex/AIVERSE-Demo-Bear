// taiga_core: stage 1 of the AIVERSE port. Spawns the forest as entities, moves the bear exactly like the three.js game
// (the port of player() of docs/world.js in taiga::BearMotion on the bear entity) and keeps the terrain resource.
//   - DirectControl keeps reading the stick (InputFlow); its own hero movement is switched off (kHookSpeed x0). The
//     stick is turned back into the original controls: forward / turn (tank steering), Shift = run.
//   - Each sim tick runs the original controller at 60 frames per second (step(1/60) = 2 substeps of 1/120).
//   - The bear's Transform / Unit::facing / AuthoredPose (height, tilt) are written from the controller every tick;
//     a Transform moved by another module since the last tick (a push, a hit) is taken over by the controller.
//   - Forest: when a patch (16 m) of the seeded world is generated (the bear comes within kSpawnPatches of it, or a
//     collision query reaches it) each of its trees, rocks and logs becomes an entity (Components.h): a unit of its
//     forest type, posed with AuthoredPose, drawn and hashed by the engine, with taiga::Obstacle for its shape. A broken
//     trunk turns its entity into a stump entity, a landed trunk becomes a log entity.
//   - Saves: entities and taiga::BearMotion are persistent; after a load the obstacle index of the terrain resource is
//     rebuilt from the entities and the controller continues from its record, bit exact.
#include "TaigaWorld.h"
#include "engine/game/Components.h"
#include "engine/game/DirectControl.h"
#include "engine/sim/CommonComponents.h"
#include <cmath>
#include <algorithm>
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
        state.values["fallen"] = 0;   // trunks landed so far (seq of the next one)
        // the bear's AuthoredPose (height, tilt) and the forest's are added at run time: saves must carry them
        // (GameCore registers the component only for maps that author poses)
        PersistentEcsRegistry::ComponentValue probe;
        if (!sim.persistentEcs().componentDefault("game.authored_pose", probe))
            sim.registerPersistentComponent<AuthoredPose>("game.authored_pose", 1);
        if (!sim.persistentEcs().componentDefault("taiga.obstacle", probe)) {
            sim.registerPersistentComponent<taiga::Obstacle>("taiga.obstacle", 1);
            sim.registerPersistentComponent<taiga::BrokenTree>("taiga.broken_tree", 1);
            sim.registerPersistentComponent<taiga::BearMotion>("taiga.bear_motion", 1);
        }
    }

    // The terrain resource; after a load (or in a fresh simulation from a save) its obstacle index no longer matches
    // the entities: rebuild it from them.
    static taiga::Terrain& terrain(Simulation& sim, const NativeState& state) {
        auto* h = sim.world().resource<taiga::TerrainHandle>();
        if (!h) h = &sim.world().setResource<taiga::TerrainHandle>(taiga::TerrainHandle{});
        const int64_t tick = state.values.count("tick") ? state.values.at("tick") : -1;
        if (h->t && h->t->stamp == tick) return *h->t;
        auto t = std::make_shared<taiga::Terrain>();
        std::vector<std::pair<int32_t, taiga::geo::Block>> fallen;
        sim.world().each<taiga::Obstacle>([&](Entity e, taiga::Obstacle& o) {
            taiga::geo::Block b = o.shape;
            b.id = e.packed();
            if (o.group == taiga::Obstacle::kFallen) { fallen.push_back({o.seq, b}); return; }
            t->slots[{o.i, o.j, o.seq}] = e.packed();
            if (sim.world().has<taiga::BrokenTree>(e)) t->world.adoptStump(b);
        });
        std::sort(fallen.begin(), fallen.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& [seq, b] : fallen) t->world.adoptFallen(b);
        t->stamp = tick;
        // a controller still pointing into the old index continues from its record
        sim.world().each<taiga::BearMotion>([&](Entity, taiga::BearMotion& m) { if (m.pending.empty() && m.placed) m.pending = m.ctl.save(); });
        h->t = t;
        return *t;
    }

    // Entities of the forest objects (Components.h), posed like world.js: base height of the block, size from the block.
    struct Forest {
        GameCore& game; Simulation& sim; NativeState& state; taiga::Terrain& terrain;
        uint16_t type(int i) const { return uint16_t(state.values.at(std::string("type_") + kTypes[i])); }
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
        void spawned(int i, int j, std::vector<taiga::geo::Block*>& blocks) {
            for (size_t k = 0; k < blocks.size(); k++) {
                auto& ob = *blocks[k];
                if (auto it = terrain.slots.find({i, j, int(k)}); it != terrain.slots.end()) {   // already an entity (after a load)
                    ob.id = it->second;
                    terrain.slots.erase(it);
                    continue;
                }
                const Entity e = spawn(ob);
                if (e == kNullEntity) continue;
                ob.id = e.packed();
                sim.world().add<taiga::Obstacle>(e, taiga::Obstacle{ob, taiga::Obstacle::kForest, i, j, int32_t(k)});
            }
        }
        void broken(const taiga::geo::Block& tree, taiga::geo::Block& stump) {
            auto& w = sim.world();
            const Entity old = Entity::fromPacked(tree.id);
            if (!tree.id || !w.alive(old) || !w.has<taiga::Obstacle>(old)) return;   // off the map: no entity
            const taiga::Obstacle slot = w.get<taiga::Obstacle>(old);
            w.destroy(old);
            const Entity e = spawn(stump);
            if (e == kNullEntity) return;
            stump.id = e.packed();
            w.add<taiga::Obstacle>(e, taiga::Obstacle{stump, taiga::Obstacle::kForest, slot.i, slot.j, slot.seq});
            w.add<taiga::BrokenTree>(e, taiga::BrokenTree{tree});
        }
        void landed(taiga::geo::Block& log) {
            const Entity e = spawn(log);
            if (e == kNullEntity) return;
            log.id = e.packed();
            const int32_t seq = int32_t(state.values["fallen"]++);
            sim.world().add<taiga::Obstacle>(e, taiga::Obstacle{log, taiga::Obstacle::kFallen, 0, 0, seq});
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
        taiga::Terrain& tr = terrain(sim, state);
        auto& w = tr.world;
        Forest forest{game, sim, state, tr};
        w.hooks.spawned = [&](int i, int j, std::vector<taiga::geo::Block*>& b) { forest.spawned(i, j, b); };
        w.hooks.broken = [&](const taiga::geo::Block& tree, taiga::geo::Block& stump) { forest.broken(tree, stump); };
        w.hooks.landed = [&](taiga::geo::Block& log) { forest.landed(log); };
        struct Unhook { taiga::geo::World& w; ~Unhook() { w.hooks = {}; } } unhook{w};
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
