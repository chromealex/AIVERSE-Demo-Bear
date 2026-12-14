// taiga_core: stage 1 of the AIVERSE port. Owns the shared taiga::Runtime (the C++ port of docs/world.js and the bear
// controller), moves the bear exactly like the three.js game and draws the forest around it.
//   - DirectControl keeps reading the stick (InputFlow); its own hero movement is switched off (kHookSpeed x0). The
//     stick is turned back into the original controls: forward / turn (tank steering), Shift = run.
//   - Each sim tick runs the original controller at 60 frames per second (step(1/60) = 2 substeps of 1/120).
//   - The bear's Transform / Unit::facing / AuthoredPose (height, tilt) are written from the controller every tick;
//     a Transform moved by another module since the last tick (a push, a hit) is taken over by the controller.
//   - The trees, rocks, logs, stumps and fallen trees of the seeded world are scene bodies (kHookScene) around the
//     bear, so the 800 x 800 m map needs no entity per tree and the bear collides with exactly what is drawn.
//   - Saves: the controller and the world edits (broken and fallen trees) are mirrored into the NativeState as the
//     bit patterns of their doubles ("bear", "edits"); after a load the Runtime is rebuilt from them, bit exact.
#include "TaigaWorld.h"
#include "engine/game/Components.h"
#include "engine/game/DirectControl.h"
#include "engine/sim/CommonComponents.h"
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace {
using namespace aiverse;
using namespace aiverse::game;
using taiga::geo::Kind;

constexpr const char* kTypes[] = {"pine_young", "pine", "pine_tall", "birch", "rock", "boulder", "log", "stump"};
enum BodyType { kPineYoung, kPine, kPineTall, kBirch, kRock, kBoulder, kLog, kStump, kBodyTypes };
constexpr int kDrawPatches = 4;   // patches (16 m) around the bear's patch that are drawn

std::vector<int64_t> toBits(const std::vector<double>& v) {
    std::vector<int64_t> out(v.size());
    if (!v.empty()) std::memcpy(out.data(), v.data(), v.size() * sizeof(double));
    return out;
}
std::vector<double> fromBits(const std::vector<int64_t>& v) {
    std::vector<double> out(v.size());
    if (!v.empty()) std::memcpy(out.data(), v.data(), v.size() * sizeof(double));
    return out;
}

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
    uint32_t hooks() const override { return kHookSpeed | kHookScene | kHookCamera; }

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
        sim.world().setResource<taiga::RuntimeHandle>(taiga::RuntimeHandle{std::make_shared<taiga::Runtime>()});
        // the bear's AuthoredPose (height, tilt) is added at run time: saves must carry it (GameCore registers the
        // component only for maps that author poses)
        PersistentEcsRegistry::ComponentValue probe;
        if (!sim.persistentEcs().componentDefault("game.authored_pose", probe))
            sim.registerPersistentComponent<AuthoredPose>("game.authored_pose", 1);
    }

    // After a load (or a fresh simulation from a save) the Runtime no longer matches the NativeState: rebuild it.
    static taiga::Runtime* sync(Simulation& sim, NativeState& state) {
        auto* h = sim.world().resource<taiga::RuntimeHandle>();
        if (!h) h = &sim.world().setResource<taiga::RuntimeHandle>(taiga::RuntimeHandle{std::make_shared<taiga::Runtime>()});
        auto& v = state.values;
        const int64_t tick = v.count("tick") ? v.at("tick") : -1;
        if (h->rt && h->rt->stateTick == tick) return h->rt.get();
        auto rt = std::make_shared<taiga::Runtime>();
        if (tick >= 0 && state.arrays.count("bear")) {
            rt->world.replay(fromBits(state.arrays["edits"]));
            if (rt->bear.load(rt->world, fromBits(state.arrays["bear"]))) {
                rt->placed = true;
                rt->lastX = fromQ16(v["lastX"]).toDouble(); rt->lastZ = fromQ16(v["lastZ"]).toDouble();
            }
        }
        rt->stateTick = tick;
        h->rt = rt;
        return rt.get();
    }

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
        taiga::Runtime* rt = sync(sim, state);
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
        auto& w = rt->world;
        auto& c = rt->bear;
        const double mx = t->pos.x.toDouble(), mz = t->pos.z.toDouble();
        if (!rt->placed) {
            c.place(w, taiga::toWorldX(mx), taiga::toWorldZ(mz), 0);   // player(): yaw 0, height of the ground
            c.p.y = w.ground(c.p.x, c.p.z);
            rt->placed = true;
        } else if (std::abs(mx - rt->lastX) > 1e-3 || std::abs(mz - rt->lastZ) > 1e-3) {
            c.p.x = taiga::toWorldX(mx); c.p.z = taiga::toWorldZ(mz);   // pushed by another module
        }
        // the world state other modules drive
        w.surge = taiga::var(game, sim, taiga::kVarSurge);
        w.setFrost(taiga::var(game, sim, taiga::kVarCold), taiga::var(game, sim, taiga::kVarSnow));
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
        t->prevPos = t->pos;
        t->pos = Vec3{taiga::real(nx), taiga::real(p.y), taiga::real(nz)};
        t->yaw = taiga::real(taiga::yawToTurns(p.yaw));
        unit->facing = Vec3{taiga::real(std::cos(p.yaw)), Real{}, taiga::real(-std::sin(p.yaw))};
        auto& pose = sim.world().has<AuthoredPose>(bear) ? sim.world().get<AuthoredPose>(bear) : sim.world().add<AuthoredPose>(bear);
        pose.hasY = true; pose.y = taiga::real(p.y);
        pose.rotX = taiga::real(-p.tilt * 180 / taiga::geo::kPi);   // nose up while rearing on a trunk
        pose.rotZ = Real{};
        rt->lastX = t->pos.x.toDouble(); rt->lastZ = t->pos.z.toDouble();
        // mirror for saves
        state.arrays["bear"] = toBits(c.save());
        if (state.arrays["edits"].size() != w.edits().size()) state.arrays["edits"] = toBits(w.edits());
        v["lastX"] = q16(t->pos.x); v["lastZ"] = q16(t->pos.z);
        v["tick"] = int64_t(sim.tick());
        rt->stateTick = v["tick"];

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

    // world.js boom(): the camera is pulled in front of trunks, boulders, fallen logs and slopes (the obstacle the bear
    // climbs is skipped)
    void camera(GameCore&, Simulation& sim, const NativeState&, CameraView& view) const override {
        taiga::Runtime* rt = taiga::runtime(sim);
        if (!rt || !rt->placed) return;
        const auto& p = rt->bear.p;
        const double length = taiga::bear::boom(rt->world, taiga::toWorldX(view.target[0]), view.target[1], taiga::toWorldZ(view.target[2]),
                                                taiga::toWorldX(view.eye[0]), view.eye[1], taiga::toWorldZ(view.eye[2]),
                                                p.hasClimb ? p.climb.ob : nullptr);
        view.distance = std::min(view.distance, length);
    }

    void sceneBodies(GameCore&, Simulation& sim, const NativeState& state, std::vector<Body>& out) const override {
        taiga::Runtime* rt = taiga::runtime(sim);
        if (!rt || !rt->placed) return;
        auto& w = rt->world;
        uint16_t types[kBodyTypes];
        for (int i = 0; i < kBodyTypes; i++) types[i] = uint16_t(state.values.at(std::string("type_") + kTypes[i]));
        // posed like world.js: base height of the block, size from the block (models are built at the sizes below)
        auto put = [&](uint16_t type, double x, double y, double z, double fx, double fz, double sx, double sy, double sz, double rotZ = 0) {
            const double mx = taiga::toMapX(x), mz = taiga::toMapZ(z);
            if (mx < 1 || mz < 1 || mx > taiga::kMapSize - 1 || mz > taiga::kMapSize - 1) return;
            Body b; b.type = type;
            b.pos = Vec3{taiga::real(mx), taiga::real(y), taiga::real(mz)};
            b.facing = Vec3{taiga::real(fx), Real{}, taiga::real(fz)};
            b.posed = true; b.hasY = true; b.rotZ = float(rotZ);
            b.scale[0] = float(sx); b.scale[1] = float(sy); b.scale[2] = float(sz);
            out.push_back(b);
        };
        // model sizes of tools/aiverse/make_models.py
        constexpr double kTreeH[] = {7, 14, 22, 13}, kRockR = .55, kRockH = .57, kBoulderR = 1.3, kBoulderH = 1.45, kLogHalf = 1.6, kLogR = .24;
        constexpr double kDeg = 180 / taiga::geo::kPi;
        const auto& p = rt->bear.p;
        const int pi = int(std::floor(p.x / taiga::geo::kSpan)), pj = int(std::floor(p.z / taiga::geo::kSpan));
        for (int i = pi - kDrawPatches; i <= pi + kDrawPatches; i++)
            for (int j = pj - kDrawPatches; j <= pj + kDrawPatches; j++)
                for (const auto& ob : w.patch(i, j).blocks) {
                    // a fixed per-object turn so identical models don't line up
                    const double a = std::fmod(std::abs(ob->x * 12.9898 + ob->z * 78.233), 6.2831853);
                    switch (ob->kind) {
                    case Kind::Tree: {
                        if (w.broken(*ob)) continue;   // drawn as its stump
                        const int t = ob->birch ? kBirch : ob->h > 17 ? kPineTall : ob->h > 11 ? kPine : kPineYoung;
                        const double k = ob->h / kTreeH[t == kBirch ? 3 : t == kPineTall ? 2 : t == kPine ? 1 : 0];
                        put(types[t], ob->x, ob->y, ob->z, std::cos(a), std::sin(a), k, k, k);
                        break;
                    }
                    case Kind::Rock: {
                        const bool big = ob->r > .9;
                        const double r = ob->r / (big ? kBoulderR : kRockR), h = ob->h / (big ? kBoulderH : kRockH);
                        put(types[big ? kBoulder : kRock], ob->x, ob->y, ob->z, std::cos(a), std::sin(a), r, h, r);
                        break;
                    }
                    case Kind::Log:   // the model lies along its +x, centred on its axis
                        put(types[kLog], ob->x, (ob->y1 + ob->y2) * .5 + ob->r * .83, ob->z, -ob->dz, ob->dx,
                            ob->half / kLogHalf, ob->r / kLogR, ob->r / kLogR, std::atan2(ob->y2 - ob->y1, 2 * ob->half) * kDeg);
                        break;
                    default: break;
                    }
                }
        const double reach = (kDrawPatches + 1) * taiga::geo::kSpan;
        w.eachStump([&](const taiga::geo::Block& s) {
            if (std::abs(s.x - p.x) < reach && std::abs(s.z - p.z) < reach) put(types[kStump], s.x, s.y, s.z, 1, 0, s.r / .2, 1, s.r / .2);
        });
        w.eachFallen([&](const taiga::geo::Block& l) {
            if (std::abs(l.x - p.x) < reach && std::abs(l.z - p.z) < reach)
                put(types[kLog], l.x, w.ground(l.x, l.z) + l.r * .83, l.z, -l.dz, l.dx, l.half / kLogHalf, l.r / kLogR, l.r / kLogR);
        });
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaCore() { return std::make_unique<TaigaCore>(); }
