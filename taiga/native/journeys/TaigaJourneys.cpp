// taiga_journeys (stage 4): skills and expeditions of the original docs/journeys.js, with the expedition journal
// on the engine's quest-journal package. Skills grow from what the bear does (swim, run, dig/build, mark trees,
// catch) and are published as taiga_skill_* for the modules that apply them. Expeditions start with the rules
// commands trip_<trail> and end with trip_cancel or by returning to the start with the trail's reward.
// Bus (TaigaBus.h): reads taiga_fish, taiga_game, taiga_marks, taiga_alert, taiga_sleeping, taiga_lost, taiga_hunting,
// taiga_den*, taiga_village*; writes taiga_skill_*, taiga_trip, taiga_trip_x/z (the guide arrow), taiga_trip_count;
// consumes its mailbox taiga_scoops; sends rewards to taiga_construction's taiga_stock_add_*.
#include "Guide.h"
#include "../construction/Settlement.h"
#include "../shared/TaigaHero.h"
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
        else if (def.id == "trip_track") { j.tracking = !j.tracking; j.waypoint = false; ok = true; }
        else if (def.id == "trip_navigate") {   // atlas.js outposts: show / clear the path to a hut
            const int i = scriptArgIndex(def, "hut");
            const int64_t hut = i < 0 || size_t(i) >= cmd.args.size() ? -1 : cmd.args[size_t(i)];
            const auto list = huts(game, sim);
            j.tracking = false;
            if (hut < 0 || size_t(hut) >= list.size()) j.waypoint = false;
            else { j.waypoint = true; j.waypointX = list[size_t(hut)].x; j.waypointZ = list[size_t(hut)].z; }
            ok = true;
        }
        else if (def.id.rfind("trip_", 0) == 0) {
            if (bus::flag(game, sim, bus::kLost) || bus::flag(game, sim, bus::kSleeping) || bus::flag(game, sim, bus::kAlert)) return false;
            for (int trail = 0; trail < t::kTrails; ++trail) {
                if (def.id != std::string("trip_") + t::trails()[size_t(trail)].id) continue;
                const m::P from = home(game, sim, *me);
                const auto opts = t::options(world(game, sim, frame), j.atlas, from);
                ok = t::start(j.atlas, opts[size_t(trail)], from, *me, sim.tick(), notes);
                if (ok) { j.tracking = false; j.waypoint = false; }
            }
        }
        for (const auto& msg : notes.messages) game.postMessage(sim, 1, msg, {}, 4.4f);
        t::write(j, state);
        publish(game, sim, j, *me, guideOf(game, sim, j, {me->x, me->z, Real{}, false, false}));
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
        // Hunting pressure (atlas.areas): cleared each winter, decays while the year runs, loaded by every catch.
        const int64_t winters = bus::get(game, sim, bus::kWinters).floorInt();
        if (j.areasYear != winters) { j.areas.clear(); j.areasYear = winters; }
        if (bus::flag(game, sim, bus::kStarted)) taiga::areas::decay(j.areas, dt);
        const taiga::trips::Scent scent = scentOf(game, sim);
        if (!paused) {
            if (j.tracking && scent.present) train(sk::kScent, moved * m::k(.42));
            if (caught || meat > j.gameSeen) {
                const auto& area = taiga::areas::disturb(j.areas, me->x, me->z, caught);
                if (area.load >= 2_fx && area.load < 3_fx)
                    notes.push_back(caught ? "Косяк редеет · смените место ловли" : "Звери уходят из угодий · включите обоняние");
            }
        }
        j.marksSeen = marks;
        j.gameSeen = meat;
        j.fishSeen = fish;
        // The N, J and X keys (main.js KeyN: track, KeyJ: the field book, KeyX: its expedition page; the view script
        // opens the book on a change of the press counters).
        // (main.js keydown: not while the planning panel or the camp overview takes the keys; in the book only J / X)
        {
            const int modal = bus::get(game, sim, "taiga_modal").floorInt();
            const bool free = modal != 2 && !bus::flag(game, sim, "taiga_planning");
            const bool n = taiga::hero::key(game, sim, "track"), jk = taiga::hero::key(game, sim, "journal"),
                       x = taiga::hero::key(game, sim, "expeditions");
            if (n && free && modal == 0) { j.tracking = !j.tracking; j.waypoint = false; }
            if (jk && free) ++j.bookPresses;
            if (x && free) ++j.tripPresses;
        }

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
        t::checkWaypoint(j, huts(game, sim), *me);
        t::write(j, state);
        publish(game, sim, j, *me, guideOf(game, sim, j, b));
    }

    // The guide line, the field book's expedition and skill pages (atlas.js) for scripts/view/camp.lua.
    Json viewSnapshot(GameCore& game, Simulation& sim, uint8_t viewer) const override {
        if (viewer != 1) return Json();
        const auto frame = taiga::site::Frame::of(game);
        const auto me = bear(game, sim, frame);
        const NativeState* st = own(game, sim);
        if (!me || !st) return Json();
        const t::Journeys j = t::read(*st);
        auto mapPoint = [&](Real x, Real z) {
            const Vec3 p = frame.toMap(x, z);
            Json o = Json::object();
            o.set("x", Json::number(p.x)); o.set("z", Json::number(p.z));
            return o;
        };
        auto dist = [&](Real x, Real z) { return std::to_string(m::round(m::hypot(x - me->x, z - me->z))); };
        Json out = Json::object();
        const t::Guide g = guideOf(game, sim, j, {me->x, me->z, Real{}, false, false});
        Json guide = Json::object();
        guide.set("shown", Json::fromBool(g.shown));
        guide.set("title", Json::string(g.title));
        guide.set("task", Json::string(g.task));
        guide.set("target", Json::fromBool(g.target));
        if (g.target) { guide.set("at", mapPoint(g.at.x, g.at.z)); guide.set("distance", Json::string(dist(g.at.x, g.at.z) + " м")); }
        out.set("guide", guide);
        out.set("tracking", Json::fromBool(j.tracking));
        out.set("book", Json::number(j.bookPresses));
        out.set("tripsKey", Json::number(j.tripPresses));
        // Expeditions page (showRoutes).
        int64_t total = 0;
        for (auto c : j.atlas.counts) total += c;
        const auto hutList = huts(game, sim);
        out.set("tripStats", Json::string("Завершено за весь род · " + std::to_string(total) + "\u00A0\u00A0 Стоянки · " + std::to_string(hutList.size())));
        const bool blocked = bus::flag(game, sim, bus::kSleeping) || bus::flag(game, sim, bus::kLost) || bus::flag(game, sim, bus::kAlert);
        out.set("alert", Json::fromBool(bus::flag(game, sim, bus::kAlert)));
        out.set("blocked", Json::fromBool(blocked));
        const m::P from = home(game, sim, *me);
        out.set("home", mapPoint(j.atlas.trip.active ? j.atlas.trip.originX : from.x, j.atlas.trip.active ? j.atlas.trip.originZ : from.z));
        out.set("bear", mapPoint(me->x, me->z));
        out.set("mapSize", Json::number(game.mapData()["size"][size_t(0)].integer(800)));
        Json goals = Json::array();
        if (j.atlas.trip.active) {
            const auto r = t::route(j.atlas, {me->x, me->z, Real{}, false, false});
            const auto& d = t::trails()[size_t(j.atlas.trip.trail)];
            Json o = mapPoint(r.at.x, r.at.z);
            o.set("title", Json::string(std::string(d.name) + " · " + dist(r.at.x, r.at.z) + " м"));
            o.set("detail", Json::string(r.task + " · " + t::bounty(j.atlas.trip.trail)));
            goals.push(o);
            out.set("trip", Json::fromBool(true));
        } else {
            const auto opts = t::options(world(game, sim, frame), j.atlas, from);
            for (size_t i = 0; i < opts.size(); ++i) {
                const auto& d = t::trails()[size_t(opts[i].trail)];
                Json o = mapPoint(opts[i].x, opts[i].z);
                o.set("id", Json::string(d.id));
                o.set("title", Json::string(std::to_string(i + 1) + "\u00A0\u00A0" + d.name + " · " + dist(opts[i].x, opts[i].z) + " м"));
                o.set("detail", Json::string(d.hint));
                o.set("reward", Json::string(t::bounty(opts[i].trail) + " · " + sk::defs()[size_t(d.skill)].name + " +20"));
                goals.push(o);
            }
            out.set("trip", Json::fromBool(false));
        }
        out.set("goals", goals);
        Json outposts = Json::array();
        for (size_t i = 0; i < hutList.size() && i < 24; ++i) {
            const auto& h = hutList[i];
            const bool active = j.waypoint && m::hypot(h.x - j.waypointX, h.z - j.waypointZ) < m::k(.01);
            Json o = mapPoint(h.x, h.z);
            o.set("title", Json::string("Стоянка " + std::to_string(i + 1) + " · " + dist(h.x, h.z) + " м"));
            o.set("detail", Json::string("Еда " + std::to_string(-m::floor(-h.food)) + "% · " + (active ? "Убрать метку" : "Показать путь")));
            o.set("active", Json::fromBool(active));
            outposts.push(o);
        }
        out.set("huts", outposts);
        Json hot = Json::array();
        for (const auto& a : j.areas) if (a.load >= m::k(1.65)) hot.push(mapPoint(a.x, a.z));
        out.set("areas", hot);
        // Skills page (showSkills).
        Json list = Json::array();
        for (int s = 0; s < sk::kSkills; ++s) {
            const auto& d = sk::defs()[size_t(s)];
            const int n = j.skills.levelOf(s);
            const int64_t points = j.skills.practice[size_t(s)].floorInt();
            Json o = Json::object();
            o.set("name", Json::string(std::string(d.name) + " · " + std::to_string(n) + "/5"));
            o.set("points", Json::string(n == 5 ? std::string("Освоено") : std::to_string(points) + " / " + std::to_string(sk::kThresholds[size_t(n + 1)])));
            const int64_t span = n == 5 ? 1 : sk::kThresholds[size_t(n + 1)] - sk::kThresholds[size_t(n)];
            const int64_t value = n == 5 ? 1 : points - sk::kThresholds[size_t(n)];
            o.set("fill", Json::number(Real::fromRatio(std::clamp<int64_t>(value, 0, span), span)));
            o.set("effect", Json::string(n ? sk::effect(s, n) : "Далее · " + sk::effect(s, 1)));
            o.set("hint", Json::string(d.hint));
            list.push(o);
        }
        out.set("skills", list);
        out.set("scentButton", Json::string(j.tracking ? "Отключить обоняние" : "Включить обоняние"));
        out.set("localGame", Json::string(t::localGame(j, *me)));
        return out;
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
    static const NativeState* own(GameCore& game, Simulation& sim) {
        const auto ids = game.native().ids();
        const auto* store = sim.world().resourceConst<NativeStore>();
        for (size_t i = 0; i < ids.size(); ++i)
            if (ids[i] == "taiga_journeys") return store && i < store->modules.size() ? &store->modules[i] : nullptr;
        return nullptr;
    }
    // Finished huts of the camp (taiga_construction's state, the same stage), work spots in world metres.
    static std::vector<t::Hut> huts(GameCore& game, Simulation& sim) {
        std::vector<t::Hut> out;
        const auto ids = game.native().ids();
        const auto* store = sim.world().resourceConst<NativeStore>();
        for (size_t i = 0; i < ids.size(); ++i) {
            if (ids[i] != "taiga_construction" || !store || i >= store->modules.size()) continue;
            for (const auto& a : taiga::build::read(store->modules[i]).lots)
                if (a.kind == taiga::build::kHut && a.progress >= 1_fx) out.push_back({a.workX, a.workZ, a.food});
        }
        return out;
    }
    static t::Scent scentOf(GameCore& game, Simulation& sim) {
        t::Scent s;
        s.present = bus::flag(game, sim, "taiga_scent");
        const m::P at = taiga::site::Frame::of(game).toWorld({bus::get(game, sim, "taiga_scent_x"), Real{}, bus::get(game, sim, "taiga_scent_z")});
        s.x = at.x; s.z = at.z;
        s.kind = int(bus::get(game, sim, "taiga_scent_kind").floorInt());
        return s;
    }
    static t::Guide guideOf(GameCore& game, Simulation& sim, const t::Journeys& j, const t::BearState& b) {
        return t::guide(j, b, bus::flag(game, sim, bus::kAlert), scentOf(game, sim), j.skills.levelOf(sk::kScent));
    }
    static void publish(GameCore& game, Simulation& sim, const t::Journeys& j, m::P me, const t::Guide& g) {
        const auto frame = taiga::site::Frame::of(game);
        bus::set(game, sim, "taiga_guide", g.target ? 1_fx : Real{});
        if (g.target) {
            const Vec3 at = frame.toMap(g.at.x, g.at.z);
            bus::set(game, sim, "taiga_guide_x", at.x);
            bus::set(game, sim, "taiga_guide_z", at.z);
        }
        bus::set(game, sim, "taiga_tracking", j.tracking ? 1_fx : Real{});
        const size_t before = size_t(bus::get(game, sim, "taiga_areas").floorInt());
        bus::set(game, sim, "taiga_areas", m::num(int64_t(j.areas.size())));
        for (size_t i = 0; i < j.areas.size(); ++i) {
            const auto& a = j.areas[i];
            const Vec3 at = frame.toMap(a.x, a.z);
            bus::set(game, sim, taiga::areas::var(i, "x").c_str(), at.x);
            bus::set(game, sim, taiga::areas::var(i, "z").c_str(), at.z);
            bus::set(game, sim, taiga::areas::var(i, "load").c_str(), m::num((a.load * 100_fx).floorInt()));
            bus::set(game, sim, taiga::areas::var(i, "fish").c_str(), a.fish ? 1_fx : Real{});
        }
        for (size_t i = j.areas.size(); i < before; ++i) bus::set(game, sim, taiga::areas::var(i, "load").c_str(), Real{});
        for (int s = 0; s < sk::kSkills; ++s) bus::set(game, sim, sk::defs()[size_t(s)].bus, m::num(j.skills.levelOf(s)));
        const auto& trip = j.atlas.trip;
        bus::set(game, sim, kTrip, trip.active ? m::num(trip.trail + 1) : Real{});
        bus::set(game, sim, kTripStage, m::num(trip.active ? t::stageOf(j.atlas) : 0));
        int64_t total = 0;
        for (auto c : j.atlas.counts) total += c;
        bus::set(game, sim, kTripCount, m::num(total));
        if (trip.active) {
            const auto r = t::route(j.atlas, {me.x, me.z, Real{}, false, false});
            const Vec3 at = frame.toMap(r.at.x, r.at.z);  // bus positions: map metres
            bus::set(game, sim, kTripX, at.x);
            bus::set(game, sim, kTripZ, at.z);
        }
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaJourneys() { return std::make_unique<TaigaJourneys>(); }
