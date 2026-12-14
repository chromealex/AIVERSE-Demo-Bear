// taiga_construction (stage 4): the camp of the original docs/building.js and docs/construction.js. The player
// orders buildings with the rules commands build_<kind> (a point on the map), takes them down with build_remove and
// works with taiga_labor (the interact action): deliver materials, build, gather supplies, eat from a cache. The
// queue, stock and caches live in NativeState (Settlement.h); finished buildings, sites and supply nodes are
// GameCore units of the types in rules.json (rebuilt from the state, so rollback and loading only need the state).
// Bus (TaigaBus.h): reads taiga_food, taiga_food_overflow, taiga_winters, taiga_sleeping, taiga_hunting, taiga_lost,
// taiga_den*, taiga_skill_strength; writes taiga_insulation, taiga_resting, taiga_sheltered, taiga_village* (map metres),
// taiga_stock_*, taiga_build_*; sends cache meals to the mailbox taiga_food_add and strokes to taiga_scoops.
#include "Settlement.h"
#include "../save/Migrations.h"
#include "../shared/TaigaSite.h"
#include "../survival/TaigaBus.h"
#include "engine/game/Script.h"
#include <memory>
#include <stdexcept>

namespace {
using namespace aiverse;
using namespace aiverse::game;
namespace b = taiga::build;
namespace m = taiga::m;

// Bus names owned by this module (others are in TaigaBus.h).
constexpr const char* kStock[3] = {"taiga_stock_logs", "taiga_stock_branches", "taiga_stock_grass"};
constexpr const char* kStockAdd[3] = {"taiga_stock_add_logs", "taiga_stock_add_branches", "taiga_stock_add_grass"};  // mailboxes (expedition rewards, fallen trees)
constexpr const char* kBuildProgress = "taiga_build_progress";   // 0..100 of the active order
constexpr const char* kBuildTarget = "taiga_build_target";       // 0/1, with _x / _z: where the arrow points
constexpr const char* kBuildOrders = "taiga_build_orders";       // queued orders
constexpr const char* kVillage = "taiga_village", *kVillageX = "taiga_village_x", *kVillageZ = "taiga_village_z";
constexpr const char* kScoops = "taiga_scoops";                  // mailbox of taiga_journeys (strength practice)
constexpr const char* kFoodAdd = taiga::bus::kFoodAdd;
const char* const kSupplyTypes[3] = {"supply_logs", "supply_branches", "supply_grass"};

class TaigaConstruction final : public NativeModule {
public:
    void setup(GameCore& game, Simulation& sim, NativeState& state, const Json& config) const override {
        for (const auto& t : b::types())
            if (game.rules().findType(t.id) < 0) throw std::runtime_error(std::string("native module 'taiga_construction': rules type '") + t.id + "' is missing");
        for (const char* t : kSupplyTypes)
            if (game.rules().findType(t) < 0) throw std::runtime_error(std::string("native module 'taiga_construction': rules type '") + t + "' is missing");
        if (game.rules().findType("build_site") < 0) throw std::runtime_error("native module 'taiga_construction': rules type 'build_site' is missing");
        b::Settlement s;
        if (config["stock"].isArray() && config["stock"].size() == 3)
            for (size_t i = 0; i < 3; ++i) s.stock[i] = config["stock"][i].integer(s.stock[i]);
        b::write(s, state);
        state.values["unitsDirty"] = 1;
        state.values["nodesCell"] = INT64_MIN;
        (void)sim;
    }

    bool scriptCommand(GameCore& game, Simulation& sim, NativeState& state, const ScriptCommandDef& def, const Command& cmd) const override {
        if (cmd.player != 1) return false;
        const auto frame = taiga::site::Frame::of(game);
        const auto bear = bearPose(game, sim, frame);
        if (!bear) return false;
        b::Settlement s = b::read(state);
        b::Outcome out;
        bool accepted = false;
        if (def.id == "taiga_labor") {
            state.values["labor"] = 1;  // handled in tick, with the job and the HUD of that tick
            return true;
        }
        const int at = scriptArgIndex(def, "at");
        if (at < 0 || size_t(at + 1) >= cmd.args.size()) return false;
        const m::P aim = frame.toWorld({fromQ16(cmd.args[size_t(at)]), Real{}, fromQ16(cmd.args[size_t(at + 1)])});
        if (def.id == "build_remove") {
            const auto r = b::pickRemoval(*bear, s.lots, aim.x, aim.z);
            if (!r.error.empty()) out.messages.push_back(r.error);
            else accepted = b::remove(s, r.index, out);
        } else if (def.id.rfind("build_", 0) == 0) {
            const auto kind = b::kindOf(def.id.substr(6));
            if (!kind) return false;
            // The site faces the bear: its entrance side is the one the bear comes from.
            const Real yaw = m::atan2r(-(bear->z - aim.z), bear->x - aim.x);
            const auto check = b::blueprint(query(game, sim, frame), *bear, s.lots, den(game, sim), *kind, aim.x, aim.z, yaw);
            if (!check.ok()) out.messages.push_back(check.error);
            else accepted = b::place(s, check, out);
        }
        apply(game, sim, state, frame, s, out);
        return accepted;
    }

    void tick(GameCore& game, Simulation& sim, NativeState& state) const override {
        const auto frame = taiga::site::Frame::of(game);
        const auto bear = bearPose(game, sim, frame);
        if (!bear) return;
        b::Settlement s = b::read(state);
        b::Outcome out;
        namespace bus = taiga::bus;
        for (int i = 0; i < 3; ++i) {
            const Real add = bus::take(game, sim, kStockAdd[i]);
            if (add > Real{}) s.stock[size_t(i)] += add.floorInt();
        }
        // Moving: the bear moved more than 2 cm since the last tick (the original stops work on any steering).
        auto& v = state.values;
        const Real lastX = fromQ16(v["bearX"]), lastZ = fromQ16(v["bearZ"]);
        const bool moving = v.count("bearSeen") && m::hypot(bear->x - lastX, bear->z - lastZ) > m::k(.02);
        v["bearX"] = q16(bear->x); v["bearZ"] = q16(bear->z); v["bearSeen"] = 1;

        b::Facts f;
        f.bear = *bear; f.moving = moving;
        f.food = bus::get(game, sim, bus::kFood);
        f.overflow = bus::get(game, sim, bus::kFoodOverflow);
        f.winters = bus::get(game, sim, bus::kWinters).floorInt();
        f.busy = bus::flag(game, sim, bus::kSleeping) || bus::flag(game, sim, bus::kHunting) || bus::flag(game, sim, bus::kLost);
        f.strength = int(bus::get(game, sim, bus::kSkillStrength).floorInt());
        f.den = den(game, sim);
        b::Input in;
        in.labor = v["labor"] != 0;
        v["labor"] = 0;

        // Supply nodes around the bear: rebuilt when it enters another 7 m cell or a node is used up.
        const auto q = query(game, sim, frame);
        const int64_t cell = b::cellId(m::floor(bear->x / 7_fx), m::floor(bear->z / 7_fx));
        const auto nodes = b::supplies(q, {bear->x, bear->z}, s.used);
        const size_t usedBefore = s.used.size();
        const b::Hud hud = b::step(s, f, in, sim.dt(), nodes, out);
        if (cell != v["nodesCell"] || s.used.size() != usedBefore) { v["nodesCell"] = cell; v["nodesDirty"] = 1; }

        // Bus outputs.
        bus::set(game, sim, bus::kInsulation, m::num(out.insulation));
        bus::set(game, sim, bus::kResting, out.resting ? 1_fx : Real{});
        bus::set(game, sim, bus::kSheltered, out.sheltered ? 1_fx : Real{});
        if (out.foodAdd > Real{}) bus::add(game, sim, kFoodAdd, out.foodAdd);
        if (out.scoops > 0) bus::add(game, sim, kScoops, m::num(out.scoops));
        bus::set(game, sim, kBuildTarget, hud.target ? 1_fx : Real{});
        bus::set(game, sim, "taiga_build_target_x", hud.targetAt.x);
        bus::set(game, sim, "taiga_build_target_z", hud.targetAt.z);
        const int active = b::pending(s, {bear->x, bear->z});
        bus::set(game, sim, kBuildProgress, active >= 0 ? s.lots[size_t(active)].progress * 100_fx : Real{});
        bus::set(game, sim, kBuildOrders, m::num(int64_t(b::orders(s).size())));
        // The hint line changes rarely: post it as a message when it does (HUD documents show the counters).
        const std::string line = hud.message + (hud.action.empty() ? "" : " · E · " + hud.action);
        uint64_t fnv = 1469598103934665603ull;  // FNV-1a: the same on every platform (the value is in the hashed state)
        for (const unsigned char c : line) fnv = (fnv ^ c) * 1099511628211ull;
        const int64_t hash = int64_t(fnv >> 1);
        if (hash != v["hintHash"] && !line.empty() && sim.tick() >= uint32_t(v["hintTick"]) + sim.tickRate() * 2) {
            v["hintHash"] = hash; v["hintTick"] = sim.tick();
            game.postMessage(sim, 1, line, {}, 3.f, "hint");
        }
        apply(game, sim, state, frame, s, out);
    }

    // Desktop Debug hot reload keeps NativeState: bring an older schema up to this build's (save/Migrations.h).
    bool adoptState(GameCore&, Simulation&, NativeState& state) const override {
        return taiga::save::upgrade(state, b::kSchema, taiga::save::constructionSteps());
    }

private:
    static std::optional<b::Bear> bearPose(GameCore& game, Simulation& sim, const taiga::site::Frame& f) {
        const Entity e = taiga::findBear(game, sim);
        if (e == kNullEntity) return std::nullopt;
        const auto* t = sim.world().tryGet<Transform>(e);
        if (!t) return std::nullopt;
        const m::P p = f.toWorld(t->pos);
        return b::Bear{p.x, p.z, m::radiansFromEngineYaw(t->yaw)};
    }
    static b::Den den(GameCore& game, Simulation& sim) {
        namespace bus = taiga::bus;
        b::Den d;
        d.placed = bus::flag(game, sim, bus::kDen);
        const m::P at = taiga::site::Frame::of(game).toWorld({bus::get(game, sim, bus::kDenX), Real{}, bus::get(game, sim, bus::kDenZ)});  // bus: map metres
        d.x = at.x; d.z = at.z;
        d.yaw = m::radiansFromEngineYaw(bus::get(game, sim, bus::kDenYaw));
        return d;
    }
    static b::SiteQuery query(GameCore& game, Simulation& sim, const taiga::site::Frame& f) {
        b::SiteQuery q;
        q.bank = [&game, &sim, f](Real x, Real z) { return taiga::site::bank(game, sim, f, x, z); };
        q.ground = [&game, &sim, f](Real x, Real z) { return taiga::site::ground(game, sim, f, x, z); };
        q.clearance = [&game, &sim, f](Real x, Real z) { return taiga::site::clearance(game, sim, f, x, z); };
        return q;
    }

    // Write the state back, post the notes and keep the structure units in step with the lots.
    static void apply(GameCore& game, Simulation& sim, NativeState& state, const taiga::site::Frame& f, const b::Settlement& s, const b::Outcome& out) {
        b::write(s, state);
        for (const auto& msg : out.messages) game.postMessage(sim, 1, msg, {}, 3.3f);
        for (int i = 0; i < 3; ++i) taiga::bus::set(game, sim, kStock[i], m::num(s.stock[size_t(i)]));
        taiga::bus::set(game, sim, kVillage, s.village ? 1_fx : Real{});
        // The village is published in map metres (the Transform frame), as its reader (taiga_family) asked.
        const Vec3 village = f.toMap(s.villageX, s.villageZ);
        taiga::bus::set(game, sim, kVillageX, village.x);
        taiga::bus::set(game, sim, kVillageZ, village.z);
        auto& v = state.values;
        if (out.structuresChanged || out.sitesChanged || v["unitsDirty"]) { rebuildLots(game, sim, state, f, s); v["unitsDirty"] = 0; }
        if (v["nodesDirty"]) { rebuildNodes(game, sim, state, f, s); v["nodesDirty"] = 0; }
    }
    static void clear(Simulation& sim, std::vector<int64_t>& units) {
        for (const int64_t packed : units)
            if (auto* u = sim.world().tryGet<Unit>(Entity::fromPacked(uint64_t(packed)))) u->hp = Real{};
        units.clear();
    }
    static Entity place(GameCore& game, Simulation& sim, const taiga::site::Frame& f, const char* type, Real x, Real z, Real yaw) {
        const int id = game.rules().findType(type);
        if (id < 0) return kNullEntity;
        Vec3 at = f.toMap(x, z);
        at.y = game.groundHeight(sim, at);
        const Entity e = game.spawn(sim, uint16_t(id), 0, at);
        if (e == kNullEntity) return e;
        const Real turns = m::engineYawFromRadians(yaw);
        if (auto* t = sim.world().tryGet<Transform>(e)) { t->yaw = turns; t->prevPos = t->pos; }
        if (auto* u = sim.world().tryGet<Unit>(e)) u->facing = {fxSinTurns(turns), Real{}, fxCosTurns(turns)};
        return e;
    }
    static void rebuildLots(GameCore& game, Simulation& sim, NativeState& state, const taiga::site::Frame& f, const b::Settlement& s) {
        auto& units = state.arrays["lotUnits"];
        clear(sim, units);
        for (const auto& a : s.lots) {
            const Entity e = place(game, sim, f, a.progress >= 1_fx ? b::types()[size_t(a.kind)].id : "build_site", a.x, a.z, a.yaw);
            if (e != kNullEntity) units.push_back(int64_t(e.packed()));
        }
    }
    static void rebuildNodes(GameCore& game, Simulation& sim, NativeState& state, const taiga::site::Frame& f, const b::Settlement& s) {
        auto& units = state.arrays["nodeUnits"];
        clear(sim, units);
        const Entity bear = taiga::findBear(game, sim);
        const auto* t = bear == kNullEntity ? nullptr : sim.world().tryGet<Transform>(bear);
        if (!t) return;
        const m::P p = f.toWorld(t->pos);
        for (const auto& n : b::supplies(query(game, sim, f), p, s.used)) {
            const Entity e = place(game, sim, f, kSupplyTypes[n.kind], n.x, n.z, n.yaw);
            if (e != kNullEntity) units.push_back(int64_t(e.packed()));
        }
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaConstruction() { return std::make_unique<TaigaConstruction>(); }
