// taiga_journeys (stage 4): skills and expeditions of the original docs/journeys.js, with the expedition journal
// on the engine's quest-journal package. Skills grow from what the bear does (swim, run, dig/build, mark trees,
// catch) and are published as taiga_skill_* for the modules that apply them. Expeditions start with the rules
// commands trip_<trail> and end with trip_cancel or by returning to the start with the trail's reward.
// Bus (TaigaBus.h): reads taiga_fish, taiga_game, taiga_marks, taiga_alert, taiga_sleeping, taiga_lost, taiga_hunting,
// taiga_den*, taiga_village*; writes taiga_skill_*, taiga_trip, taiga_trip_x/z (the guide arrow), taiga_trip_count;
// consumes its mailbox taiga_scoops; sends rewards to taiga_construction's taiga_stock_add_*.
#include "Persist.h"
#include "../save/Migrations.h"
#include "../shared/TaigaSite.h"
#include "../survival/TaigaBus.h"
#include "engine/game/Script.h"
#include <memory>

namespace {
using namespace aiverse;
using namespace aiverse::game;
namespace t = taiga::trips;
namespace sk = taiga::skills;
namespace m = taiga::m;
namespace bus = taiga::bus;

constexpr const char* kTrip = "taiga_trip";            // 0 none, 1 + trail
constexpr const char* kTripStage = "taiga_trip_stage"; // quest stage of the route
constexpr const char* kTripX = "taiga_trip_x", *kTripZ = "taiga_trip_z";
constexpr const char* kTripCount = "taiga_trip_count";
constexpr const char* kScoops = "taiga_scoops";
constexpr const char* kStockAdd[3] = {"taiga_stock_add_logs", "taiga_stock_add_branches", "taiga_stock_add_grass"};

class TaigaJourneys final : public NativeModule {
public:
    void setup(GameCore&, Simulation&, NativeState& state, const Json&) const override {
        t::write(t::Journeys{}, state);
    }

    bool scriptCommand(GameCore& game, Simulation& sim, NativeState& state, const ScriptCommandDef& def, const Command& cmd) const override {
        if (cmd.player != 1) return false;
        const auto frame = taiga::site::Frame::of(game);
        const auto me = bear(game, sim, frame);
        if (!me) return false;
        t::Journeys j = t::read(state);
        t::Notes notes;
        bool ok = false;
        if (def.id == "trip_cancel") ok = t::cancel(j.atlas, sim.tick(), notes);
        else if (def.id == "trip_track") { j.tracking = !j.tracking; ok = true; }
        else if (def.id.rfind("trip_", 0) == 0) {
            if (bus::flag(game, sim, bus::kLost) || bus::flag(game, sim, bus::kSleeping) || bus::flag(game, sim, bus::kAlert)) return false;
            for (int trail = 0; trail < t::kTrails; ++trail) {
                if (def.id != std::string("trip_") + t::trails()[size_t(trail)].id) continue;
                const m::P from = home(game, sim, *me);
                const auto opts = t::options(world(game, sim, frame), j.atlas, from);
                ok = t::start(j.atlas, opts[size_t(trail)], from, *me, sim.tick(), notes);
            }
        }
        for (const auto& msg : notes.messages) game.postMessage(sim, 1, msg, {}, 4.4f);
        t::write(j, state);
        publish(game, sim, j, *me);
        return ok;
    }

    void tick(GameCore& game, Simulation& sim, NativeState& state) const override {
        const auto frame = taiga::site::Frame::of(game);
        const auto me = bear(game, sim, frame);
        if (!me) return;
        t::Journeys j = t::read(state);
        auto& v = state.values;
        const Real dt = sim.dt();
        const Real lastX = fromQ16(v["bearX"]), lastZ = fromQ16(v["bearZ"]);
        const bool seenBear = v.count("bearSeen") != 0;
        v["bearX"] = q16(me->x); v["bearZ"] = q16(me->z); v["bearSeen"] = 1;
        const Real moved = seenBear ? m::min(m::hypot(me->x - lastX, me->z - lastZ), dt * 6_fx) : Real{};
        const Real speed = dt > Real{} ? moved / dt : Real{};

        const int64_t fish = bus::get(game, sim, bus::kFish).floorInt(), meat = bus::get(game, sim, bus::kGame).floorInt();
        const int64_t marks = bus::get(game, sim, "taiga_marks").floorInt();
        if (!j.seen) { j.fishSeen = fish; j.gameSeen = meat; j.marksSeen = marks; j.seen = true; }
        const Real scoops = bus::take(game, sim, kScoops);
        std::vector<std::string> notes;
        auto train = [&](int s, Real value) {
            const int lvl = sk::train(j.skills, s, value);
            if (lvl > 0) notes.push_back(std::string(sk::defs()[size_t(s)].name) + " · уровень " + std::to_string(lvl));
        };
        const bool paused = bus::flag(game, sim, bus::kSleeping) || bus::flag(game, sim, bus::kLost);
        const bool caught = fish > j.fishSeen;
        if (!paused) {
            // journeys.js step(): swimming in deep water, running on land, strokes of digging and building,
            // tree marks, and every catch.
            const Real ground = taiga::site::ground(game, sim, frame, me->x, me->z);
            // world.js level(): the water line .48 m, raised by a flood surge (taiga_survival).
            const Real level = m::k(.48) + bus::get(game, sim, bus::kSurge);
            const bool deep = taiga::site::bank(game, sim, frame, me->x, me->z) < Real{} && ground < level - m::k(.4);
            const Real maxSpeed = m::k(2.6);
            if (deep && moved > Real{}) train(sk::kSwimming, moved * m::k(.86));
            else if (speed > maxSpeed * m::k(.85)) train(sk::kStamina, moved * m::k(.14));
            if (marks > j.marksSeen) train(sk::kScent, m::num(12 * (marks - j.marksSeen)));
            if (scoops > Real{}) train(sk::kStrength, scoops * m::k(1.5));
            if (caught || meat > j.gameSeen) train(sk::kHunting, 10_fx);
        }
        j.marksSeen = marks;
        j.gameSeen = meat;
        j.fishSeen = fish;

        t::Notes out;
        t::BearState b{me->x, me->z, speed, speed > m::k(2.6) * m::k(.85), bus::flag(game, sim, bus::kHunting)};
        if (!paused && !bus::flag(game, sim, bus::kAlert)) t::step(world(game, sim, frame), j.atlas, b, dt, caught, sim.tick(), out);
        if (out.completed) {
            const auto& def = t::trails()[size_t(out.trail)];
            for (int i = 0; i < 3; ++i) if (def.reward[size_t(i)]) bus::add(game, sim, kStockAdd[i], m::num(def.reward[size_t(i)]));
            train(def.skill, 20_fx);
        }
        for (const auto& msg : out.messages) game.postMessage(sim, 1, msg, {}, 4.4f);
        for (const auto& msg : notes) game.postMessage(sim, 1, msg, {}, 4.4f);
        t::write(j, state);
        publish(game, sim, j, *me);
    }

    // Desktop Debug hot reload keeps NativeState: bring an older schema up to this build's (save/Migrations.h).
    bool adoptState(GameCore&, Simulation&, NativeState& state) const override {
        return taiga::save::upgrade(state, t::kSchema, taiga::save::journeysSteps());
    }

private:
    static std::optional<m::P> bear(GameCore& game, Simulation& sim, const taiga::site::Frame& f) {
        const Entity e = taiga::findBear(game, sim);
        const auto* tr = e == kNullEntity ? nullptr : sim.world().tryGet<Transform>(e);
        if (!tr) return std::nullopt;
        return f.toWorld(tr->pos);
    }
    // journeys.js home(): the finished den, else the camp, else where the family started (world origin).
    static m::P home(GameCore& game, Simulation& sim, m::P) {
        const auto frame = taiga::site::Frame::of(game);  // bus positions are map metres
        if (bus::flag(game, sim, bus::kDenReady)) return frame.toWorld({bus::get(game, sim, bus::kDenX), Real{}, bus::get(game, sim, bus::kDenZ)});
        if (bus::flag(game, sim, "taiga_village"))
            return frame.toWorld({bus::get(game, sim, "taiga_village_x"), Real{}, bus::get(game, sim, "taiga_village_z")});
        return {Real{}, Real{}};
    }
    static t::World world(GameCore& game, Simulation& sim, const taiga::site::Frame& f) {
        t::World w;
        w.bank = [&game, &sim, f](Real x, Real z) { return taiga::site::bank(game, sim, f, x, z); };
        w.ground = [&game, &sim, f](Real x, Real z) { return taiga::site::ground(game, sim, f, x, z); };
        w.clearance = [&game, &sim, f](Real x, Real z) { return taiga::site::clearance(game, sim, f, x, z); };
        return w;
    }
    static void publish(GameCore& game, Simulation& sim, const t::Journeys& j, m::P me) {
        for (int s = 0; s < sk::kSkills; ++s) bus::set(game, sim, sk::defs()[size_t(s)].bus, m::num(j.skills.levelOf(s)));
        const auto& trip = j.atlas.trip;
        bus::set(game, sim, kTrip, trip.active ? m::num(trip.trail + 1) : Real{});
        bus::set(game, sim, kTripStage, m::num(trip.active ? t::stageOf(j.atlas) : 0));
        int64_t total = 0;
        for (auto c : j.atlas.counts) total += c;
        bus::set(game, sim, kTripCount, m::num(total));
        if (trip.active) {
            const auto r = t::route(j.atlas, {me.x, me.z, Real{}, false, false});
            bus::set(game, sim, kTripX, r.at.x);
            bus::set(game, sim, kTripZ, r.at.z);
        }
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaJourneys() { return std::make_unique<TaigaJourneys>(); }
