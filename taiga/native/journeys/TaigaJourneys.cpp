// taiga_journeys (stage 4): skills and expeditions of the original docs/journeys.js, with the expedition journal
// on the engine's quest-journal package. Skills grow from what the bear does (swim, run, dig/build, mark trees,
// catch) and are published as taiga_skill_* for the modules that apply them. Expeditions start with the rules
// commands trip_<trail> and end with trip_cancel or by returning to the start with the trail's reward.
// Other modules (no trigger variables between modules): publishes Skills and Trip on the bear and the
// HuntArea entities (Components.h), sends expedition rewards to taiga_construction's BuilderData::stockAdd and takes
// strength strokes from JourneyData::scoops; reads the other stages' components (TaigaOthers.h). Keys J / X / N
// arrive as this module's command.
// State (Ecs.h): JourneyData on the bear entity, hunting areas as "hunt_area" entities with HuntArea.
#include "Ecs.h"
#include "Guide.h"
#include "../construction/Ecs.h"
#include "../shared/TaigaHero.h"
#include "../save/Migrations.h"
#include "../shared/TaigaSite.h"
#include "../shared/TaigaOthers.h"
#include "engine/game/Script.h"
#include <memory>

namespace {
using namespace aiverse;
using namespace aiverse::game;
namespace t = taiga::trips;
namespace sk = taiga::skills;
namespace m = taiga::m;

// The module's command (rules.json) carries the game keys (game.json topDown.moduleActions): param = key.
enum Key : int { kKeyJournal = 0, kKeyExpeditions = 1, kKeyTrack = 2 };

class TaigaJourneys final : public NativeModule {
public:
    // J / X / N (game.json topDown.moduleActions → this module's command): kept on the bear for the tick
    void command(GameCore& game, Simulation& sim, NativeState&, const Command& c) const override {
        if (c.player != 1 || c.param < 0 || c.param > kKeyTrack) return;
        const Entity hero = taiga::findBear(game, sim);
        if (hero != kNullEntity) t::data(sim, hero).keys |= 1u << c.param;
    }
    void setup(GameCore& game, Simulation& sim, NativeState&, const Json&) const override {
        if (game.rules().findType("hunt_area") < 0) throw std::runtime_error("native module 'taiga_journeys': rules type 'hunt_area' is missing");
        t::registerComponents(sim);
    }

    bool scriptCommand(GameCore& game, Simulation& sim, NativeState&, const ScriptCommandDef& def, const Command& cmd) const override {
        if (cmd.player != 1) return false;
        const auto frame = taiga::site::Frame::of(game);
        const auto me = bear(game, sim, frame);
        if (!me) return false;
        const Entity hero = taiga::findBear(game, sim);
        t::Journeys j = t::load(sim, hero);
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
            if (others(game, sim).lost || others(game, sim).sleeping || (others(game, sim).alert != 0)) return false;
            for (int trail = 0; trail < t::kTrails; ++trail) {
                if (def.id != std::string("trip_") + t::trails()[size_t(trail)].id) continue;
                const m::P from = home(game, sim, *me);
                const auto opts = t::options(world(game, sim, frame), j.atlas, from);
                ok = t::start(j.atlas, opts[size_t(trail)], from, *me, sim.tick(), notes);
                if (ok) { j.tracking = false; j.waypoint = false; }
            }
        }
        for (const auto& msg : notes.messages) game.postMessage(sim, 1, msg, {}, 4.4f);
        t::store(game, sim, frame, hero, j);
        publish(game, sim, j, *me);
        return ok;
    }

    void tick(GameCore& game, Simulation& sim, NativeState&) const override {
        const auto frame = taiga::site::Frame::of(game);
        const auto me = bear(game, sim, frame);
        if (!me) return;
        const Entity hero = taiga::findBear(game, sim);
        t::Journeys j = t::load(sim, hero);
        const Real dt = sim.dt();
        Real lastX{}, lastZ{};
        bool seenBear = false;
        {
            auto& d = t::data(sim, hero);
            lastX = d.bearX; lastZ = d.bearZ; seenBear = d.bearSeen;
            d.bearX = me->x; d.bearZ = me->z; d.bearSeen = true;
        }
        const Real moved = seenBear ? m::min(m::hypot(me->x - lastX, me->z - lastZ), dt * 6_fx) : Real{};
        const Real speed = dt > Real{} ? moved / dt : Real{};

        const int64_t fish = others(game, sim).fish, meat = others(game, sim).game;
        const int64_t marks = others(game, sim).marks;
        if (!j.seen) { j.fishSeen = fish; j.gameSeen = meat; j.marksSeen = marks; j.seen = true; }
        const Real scoops = std::exchange(t::data(sim, hero).scoops, Real{});
        std::vector<std::string> notes;
        auto train = [&](int s, Real value) {
            const int lvl = sk::train(j.skills, s, value);
            if (lvl > 0) notes.push_back(std::string(sk::defs()[size_t(s)].name) + " · уровень " + std::to_string(lvl));
        };
        const bool paused = others(game, sim).sleeping || others(game, sim).lost;
        const bool caught = fish > j.fishSeen;
        if (!paused) {
            // journeys.js step(): swimming in deep water, running on land, strokes of digging and building,
            // tree marks, and every catch.
            const Real ground = taiga::site::ground(game, sim, frame, me->x, me->z);
            // world.js level(): the water line .48 m, raised by a flood surge (taiga_survival).
            const Real level = m::k(.48) + others(game, sim).surge;
            const bool deep = taiga::site::bank(game, sim, frame, me->x, me->z) < Real{} && ground < level - m::k(.4);
            const Real maxSpeed = m::k(2.6);
            if (deep && moved > Real{}) train(sk::kSwimming, moved * m::k(.86));
            else if (speed > maxSpeed * m::k(.85)) train(sk::kStamina, moved * m::k(.14));
            if (marks > j.marksSeen) train(sk::kScent, m::num(12 * (marks - j.marksSeen)));
            if (scoops > Real{}) train(sk::kStrength, scoops * m::k(1.5));
            if (caught || meat > j.gameSeen) train(sk::kHunting, 10_fx);
        }
        // Hunting pressure (atlas.areas): cleared each winter, decays while the year runs, loaded by every catch.
        const int64_t winters = others(game, sim).winters;
        if (j.areasYear != winters) { j.areas.clear(); j.areasYear = winters; }
        if (others(game, sim).started) taiga::areas::decay(j.areas, dt);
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
            const auto* bd = sim.world().tryGet<taiga::build::BuilderData>(hero);
            const int modal = bd ? bd->modal : 0;
            const bool free = modal != 2 && !(bd && bd->plan);
            const uint32_t keys = std::exchange(t::data(sim, hero).keys, 0u);
            const bool n = keys & (1u << kKeyTrack), jk = keys & (1u << kKeyJournal), x = keys & (1u << kKeyExpeditions);
            if (n && free && modal == 0) { j.tracking = !j.tracking; j.waypoint = false; }
            if (jk && free) ++j.bookPresses;
            if (x && free) ++j.tripPresses;
        }

        t::Notes out;
        t::BearState b{me->x, me->z, speed, speed > m::k(2.6) * m::k(.85), others(game, sim).hunting};
        if (!paused && !(others(game, sim).alert != 0)) t::step(world(game, sim, frame), j.atlas, b, dt, caught, sim.tick(), out);
        if (out.completed) {
            const auto& def = t::trails()[size_t(out.trail)];
            for (int i = 0; i < 3; ++i) taiga::build::builder(sim, hero).stockAdd[i] += def.reward[size_t(i)];
            train(def.skill, 20_fx);
        }
        for (const auto& msg : out.messages) game.postMessage(sim, 1, msg, {}, 4.4f);
        for (const auto& msg : notes) game.postMessage(sim, 1, msg, {}, 4.4f);
        t::checkWaypoint(j, huts(game, sim), *me);
        t::store(game, sim, frame, hero, j);
        publish(game, sim, j, *me);
    }

    // The guide line, the field book's expedition and skill pages (atlas.js) for scripts/view/camp.lua.
    Json viewSnapshot(GameCore& game, Simulation& sim, uint8_t viewer) const override {
        if (viewer != 1) return Json();
        const auto frame = taiga::site::Frame::of(game);
        const auto me = bear(game, sim, frame);
        const Entity hero = taiga::findBear(game, sim);
        if (!me || hero == kNullEntity) return Json();
        const t::Journeys j = t::load(sim, hero);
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
        const bool blocked = others(game, sim).sleeping || others(game, sim).lost || (others(game, sim).alert != 0);
        out.set("alert", Json::fromBool((others(game, sim).alert != 0)));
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

private:
    static std::optional<m::P> bear(GameCore& game, Simulation& sim, const taiga::site::Frame& f) {
        const Entity e = taiga::findBear(game, sim);
        const auto* tr = e == kNullEntity ? nullptr : sim.world().tryGet<Transform>(e);
        if (!tr) return std::nullopt;
        return f.toWorld(tr->pos);
    }
    // journeys.js home(): the finished den, else the camp, else where the family started (world origin).
    static m::P home(GameCore& game, Simulation& sim, m::P) {
        const auto frame = taiga::site::Frame::of(game);  // the village is in map metres, the den in world metres
        if (const auto o = others(game, sim); o.den.ready) return {o.den.x, o.den.z};
        std::optional<m::P> camp;   // the camp entity (taiga::stage4::Village), its Transform
        sim.world().eachExistingConst<taiga::stage4::Village>([&](Entity e, const taiga::stage4::Village&) {
            if (const auto* t = sim.world().tryGetConst<Transform>(e); t && !camp) camp = frame.toWorld(t->pos);
        });
        if (camp) return *camp;
        return {Real{}, Real{}};
    }
    static t::World world(GameCore& game, Simulation& sim, const taiga::site::Frame& f) {
        t::World w;
        w.bank = [&game, &sim, f](Real x, Real z) { return taiga::site::bank(game, sim, f, x, z); };
        w.ground = [&game, &sim, f](Real x, Real z) { return taiga::site::ground(game, sim, f, x, z); };
        w.clearance = [&game, &sim, f](Real x, Real z) { return taiga::site::clearance(game, sim, f, x, z); };
        return w;
    }
    // Finished huts of the camp: the hut entities' LotData (taiga_construction), in queue order, work spots in world metres.
    static std::vector<t::Hut> huts(GameCore& game, Simulation& sim) {
        std::vector<t::Hut> out;
        for (const auto& a : taiga::build::load(game, sim, taiga::findBear(game, sim)).lots)
            if (a.kind == taiga::build::kHut && a.progress >= 1_fx) out.push_back({a.workX, a.workZ, a.food});
        return out;
    }
    static taiga::others::Facts others(GameCore& game, Simulation& sim) { return taiga::others::read(sim, taiga::findBear(game, sim)); }
    static t::Scent scentOf(GameCore& game, Simulation& sim) {
        t::Scent s;
        const auto o = others(game, sim);
        s.present = o.scent;
        const m::P at = taiga::site::Frame::of(game).toWorld({o.scentX, Real{}, o.scentZ});
        s.x = at.x; s.z = at.z;
        s.kind = o.scentKind;
        return s;
    }
    static t::Guide guideOf(GameCore& game, Simulation& sim, const t::Journeys& j, const t::BearState& b) {
        return t::guide(j, b, (others(game, sim).alert != 0), scentOf(game, sim), j.skills.levelOf(sk::kScent));
    }
    static void publish(GameCore& game, Simulation& sim, const t::Journeys& j, m::P me) {
        const auto frame = taiga::site::Frame::of(game);
        auto& w = sim.world();
        Entity hero = taiga::findBear(game, sim);
        if (hero != kNullEntity) {
            if (!w.has<taiga::stage4::Skills>(hero)) w.add<taiga::stage4::Skills>(hero);
            auto& skills = w.get<taiga::stage4::Skills>(hero);
            for (int s = 0; s < sk::kSkills; ++s) skills.level[s] = j.skills.levelOf(s);
            taiga::hero::hold(sim, hero).swimming = j.skills.levelOf(sk::kSwimming);
        }
        if (hero == kNullEntity) return;
        if (!w.has<taiga::stage4::Trip>(hero)) w.add<taiga::stage4::Trip>(hero);
        auto* trip = &w.get<taiga::stage4::Trip>(hero);
        const auto& now = j.atlas.trip;
        trip->trail = now.active ? int32_t(now.trail) : -1;
        trip->stage = now.active ? int32_t(t::stageOf(j.atlas)) : 0;
        trip->count = 0;
        for (auto c : j.atlas.counts) trip->count += c;
        trip->x = trip->z = trip->goalX = trip->goalZ = Real{};
        if (now.active) {
            const Vec3 goal = frame.toMap(now.x, now.z);
            trip->goalX = goal.x; trip->goalZ = goal.z;
            const auto r = t::route(j.atlas, {me.x, me.z, Real{}, false, false});
            const Vec3 at = frame.toMap(r.at.x, r.at.z);
            trip->x = at.x; trip->z = at.z;
        }
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaJourneys() { return std::make_unique<TaigaJourneys>(); }
