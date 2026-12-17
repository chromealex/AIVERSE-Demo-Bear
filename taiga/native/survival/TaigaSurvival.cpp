// taiga_survival: stage 2 of the AIVERSE port. The year (seasons, snow, river ice), satiety and its drain,
// hibernation, digging and lining the den, the salmon of the river and fishing them. Rules in SurvivalRules.h
// (world-calendar + survival-ecology), the shore in TaigaWater.h, the module's ECS state in Components.h.
//
// State: ECS only (Components.h): Satiety, Trail, Hibernation and DenJob on the bear, Den on the den mound, Salmon and
// mech::EcologyResourceNode on every salmon, the year as the one world resource. All are registered for saves,
// rollback and the checksum in setup; the module's NativeState stays empty. Snow and ice are PHYSIS state, the flood
// level is the NEREID map water rise (derived each tick from stage 3's flood incident). Presentation: HUD overlays in rules.json read the trigger variables published
// here; messages go through GameCore::postMessage; the den mound and the salmon are rules types ("den", "salmon").
#include "Components.h"
#include "DenPath.h"
#include "SurvivalRules.h"
#include "TaigaWater.h"
#include "../construction/Components.h"
#include "../core/Components.h"
#include "../family/Components.h"
#include "../journeys/Components.h"
#include "../core/TaigaWorld.h"
#include "../shared/TaigaHero.h"
#include "engine/game/ColliderShape.h"
#include "engine/game/Components.h"
#include "engine/game/GridFields.h"
#include "engine/game/DirectControl.h"
#include "engine/physis/Physis.h"
#include "engine/world/nereid/NereidMapWaterLevel.h"
#include "engine/game/Script.h"
#include "engine/sim/CommonComponents.h"
#include <memory>
#include <stdexcept>

namespace {
using namespace aiverse;
using namespace aiverse::game;
using namespace taiga::survival;
namespace dp = taiga::den;   // DenPath.h (the class has a member den())

// ---- conversions between engine Real (map cells = metres) and the rules' world millimetres
i64 mm(Real r) { return (r * Real::fromInt(1000)).floorInt(); }
i64 mmRound(Real r) { return (r * Real::fromInt(1000) + Real::fromRatio(1, 2)).floorInt(); }   // bus values with fractions
Real metres(i64 v) { return Real::fromRatio(v, 1000); }
Real ratio(i64 v, i64 den) { return Real::fromRatio(v, den); }
i64 micro(double x) { return i64(std::llround(x * 1e6)); }
double unmicro(i64 x) { return double(x) / 1e6; }

// The shore distance of tools/aiverse/reference/world.js (geo::bankDistance, stage 1's 1:1 port; positive on land), world mm.
i64 bankMm(i64 x, i64 z) { return i64(std::llround(taiga::geo::bankDistance(double(x) / 1000.0, double(z) / 1000.0) * 1000.0)); }

// The map's frame: world mm of map cell (0, 0) (stage 1's TaigaWorld.h).
constexpr i64 kOriginXMm = i64(taiga::kOriginX * 1000), kOriginZMm = i64(taiga::kOriginZ * 1000);

// The shore of the map's water cells, read from the map once when the salmon are placed.
taiga::TaigaWater waterOf(GameCore& game) {
    std::vector<std::string> r;
    for (const auto& row : game.mapData()["terrain"]["rows"].items()) r.push_back(row.str());
    return taiga::TaigaWater(r, kOriginXMm, kOriginZMm);
}

// Trigger variables of the HUD (rules.json "overlays"): display only, never read by another module.
namespace hud {
constexpr const char* foodPct = "taiga_food_pct";      // whole percent, rounded up as the JS HUD shows it
constexpr const char* lowFood = "taiga_food_low";      // 0/1: below 24 %
constexpr const char* minutes = "taiga_time_m";        // time left in the season
constexpr const char* tens = "taiga_time_s10";
constexpr const char* ones = "taiga_time_s1";
constexpr const char* urgent = "taiga_time_urgent";    // 0/1: last minute of autumn without a den
constexpr const char* denStage = "taiga_den_stage";    // 0 none, 1 dig, 2 gather, 3 line, 4 home
constexpr const char* denDist = "taiga_den_dist";      // metres to the current den target (whole)
constexpr const char* denPct = "taiga_den_pct";        // progress of the current den stage
constexpr const char* denJob = "taiga_den_job";        // 0 none, 1 walking, 2 working
}  // namespace hud

bool registered(const Simulation& sim, const char* id) {
    for (const auto& s : sim.persistentEcs().schemas()) if (s.id == id) return true;
    return false;
}
template <class T> void component(Simulation& sim, const char* id) { if (!registered(sim, id)) sim.registerPersistentComponent<T>(id, 1); }
template <class T> void resource(Simulation& sim, const char* id) { if (!registered(sim, id)) sim.registerPersistentResource<T>(id, 1); }

class TaigaSurvival final : public NativeModule {
public:
    void setup(GameCore& game, Simulation& sim, NativeState&, const Json& config) const override {
        const std::string bear = config.getStr("bear", "bear");
        if (game.rules().findType(bear) < 0) throw std::runtime_error("native module 'taiga_survival': unknown bear type '" + bear + "'");
        for (const char* t : {"salmon", "den"})
            if (game.rules().findType(t) < 0) throw std::runtime_error(std::string("native module 'taiga_survival': rules type '") + t + "' is missing");
        component<Satiety>(sim, "taiga.survival.satiety");
        component<Trail>(sim, "taiga.survival.trail");
        component<Hibernation>(sim, "taiga.survival.hibernation");
        component<SatietyInbox>(sim, "taiga.survival.satiety_inbox");
        component<SalmonCatch>(sim, "taiga.survival.salmon_catch");
        component<DenJob>(sim, "taiga.survival.den_job");
        component<Den>(sim, "taiga.survival.den");
        component<Salmon>(sim, "taiga.survival.salmon");
        component<mech::EcologyResourceNode>(sim, "survival_ecology.resource_node");
        resource<Year>(sim, "taiga.survival.year");
        resource<WeatherPreview>(sim, "taiga.survival.weather_preview");
        registerColliderShape(sim);   // the den mound's collision shape
        sim.world().setResource<Year>();
        sim.world().setResource<WeatherPreview>();
    }

    // world.js: wading slows the bear and hibernation holds it; taiga_core moves the bear itself (its engine Speed is x0
    // through a SpeedModifier), so these reach the controller as its own water footing and as BearHold.

    static bool loaded(GameCore& game, const char* id) {
        for (const auto& m : game.native().ids()) if (m == id) return true;
        return false;
    }

    // "build_den" (stage 4's plan chose the den: construction.js sim.dig -> input.build) and "den" (scripts): the same
    // request as B. As in the JS the site is searched at the bear (seasons.js spot(world, p)); a point is ignored.
    bool scriptCommand(GameCore&, Simulation& sim, NativeState&, const ScriptCommandDef& def, const Command& cmd) const override {
        // the weather preview's slider (main.js winterScene slider.oninput: seek and stop) and play button
        // (replay.onclick: from the start again once at the end, then play / pause)
        if (def.id == "weather_seek" || def.id == "weather_play") {
            auto* pv = sim.world().resource<WeatherPreview>();
            if (!pv || !pv->on) return false;
            const i64 length = lapseTicks(sim.tickRate());
            if (def.id == "weather_seek") {
                const int i = scriptArgIndex(def, "at");
                const i64 at = i < 0 || size_t(i) >= cmd.args.size() ? 0 : cmd.args[size_t(i)];
                pv->at = std::clamp<i64>(at, 0, 1000) * length / 1000;
                pv->playing = false;
            } else {
                if (pv->at >= length) pv->at = 0;
                pv->playing = !pv->playing;
            }
            return true;
        }
        if (def.id != "den" && def.id != "build_den") return false;
        sim.world().each<DenJob>([](Entity, DenJob& job) { job.request = true; });
        return true;
    }

    // B (game.json topDown.moduleActions TaigaBuild -> this module's command, param 0): the den action once a site
    // exists (seasons.js input.build). Before that B opens stage 4's plan (main.js openPlan; taiga_construction gets
    // the same key on its own command), which answers with build_den; without stage 4 it digs here. main.js routes
    // keys to the plan while it is open and ignores the bear's keys under the field book / camp overview: dropped.
    void command(GameCore& game, Simulation& sim, NativeState&, const Command& cmd) const override {
        if (cmd.param != 0) return;
        auto& w = sim.world();
        const Entity bear = taiga::findBear(game, sim);
        auto* job = bear != kNullEntity ? w.tryGet<DenJob>(bear) : nullptr;
        if (!job) return;
        // stage 4's CampUi on the bear: the planning panel, the field book / camp overview
        if (const auto* ui = w.tryGetConst<taiga::stage4::CampUi>(bear); ui && (ui->plan || ui->modal != 0)) return;
        bool den = false;
        w.each<Den>([&](Entity, Den&) { den = true; });
        if (den || !loaded(game, "taiga_construction")) job->request = true;
    }

    // The HUD document (ui/hud/taiga.rml, scripts/view/hud.lua) reads the same display values the publish step
    // writes: {name: number} of every taiga_* HUD variable. Presentation only.
    Json viewSnapshot(GameCore& game, Simulation& sim, uint8_t viewer) const override {
        if (viewer != 1) return Json();
        Json out = Json::object();
        for (const auto& [name, value] : game.state(sim).trig.vars)
            if (name.rfind("taiga_", 0) == 0) out.set(name.substr(6), Json::number(int64_t(value.toInt())));
        return out;
    }

    void tick(GameCore& game, Simulation& sim, NativeState&) const override {
        auto& w = sim.world();
        auto* year = w.resource<Year>();
        if (!year) return;
        const i64 rate = sim.tickRate();
        const i64 tick = sim.tick();
        const Entity bear = taiga::findBear(game, sim);
        const auto* tr = bear != kNullEntity ? w.tryGet<Transform>(bear) : nullptr;
        if (!tr) return;
        if (!w.has<Satiety>(bear)) {   // the bear's survival components, once
            auto& s = w.add<Satiety>(bear);
            mech::survivalAddBody(bearSurvivalConfig(false), s.body, kBearBody);
            s.body.bodies.at(kBearBody).hunger = kStartFood;
            w.add<Hibernation>(bear);
            w.add<DenJob>(bear);
            w.add<SatietyInbox>(bear);
            auto& trail = w.add<Trail>(bear);
            trail.lastX = mm(tr->pos.x) + kOriginXMm; trail.lastZ = mm(tr->pos.z) + kOriginZMm;
        }
        auto* satiety = w.tryGet<Satiety>(bear);
        auto* job = w.tryGet<DenJob>(bear);
        auto* trail = w.tryGet<Trail>(bear);
        auto* hib = w.tryGet<Hibernation>(bear);
        if (!satiety || !job || !trail || !hib) return;
        Den* mound = nullptr;
        w.each<Den>([&](Entity, Den& d) { if (!mound) mound = &d; });
        Ctx c{game, sim, *year, *satiety, *trail, *hib, *job, mound, bear, tick, rate};
        c.x = mm(tr->pos.x) + kOriginXMm;
        c.z = mm(tr->pos.z) + kOriginZMm;
        const i64 stepX = c.x - trail->lastX, stepZ = c.z - trail->lastZ;
        trail->moving = hypotMm(stepX, stepZ) * rate > 250;   // > 0.25 m/s
        if (trail->moving) { trail->headX = stepX; trail->headZ = stepZ; }
        trail->lastX = c.x; trail->lastZ = c.z;
        if (trail->moving && !satiety->lost) trail->started = true;

        if (auto* pv = w.resource<WeatherPreview>()) {
            if (tick == 0 || (!pv->on && !pv->placed)) {   // the start screen's "Смена погоды" (map var taiga_preview)
                const auto& vars = game.state(sim).trig.vars;
                const auto it = vars.find("taiga_preview");
                pv->on = it != vars.end() && it->second.toInt() == 1;
                pv->placed = !pv->on;
            }
            if (pv->on) {
                preview(c, *pv);
                cover(c);
                river_(c);
                salmon(c);
                publish(c);
                return;
            }
        }
        cover(c);
        river_(c);
        feed(c);
        yearStep(c);
        den(c);
        salmon(c);
        lose(c);
        publish(c);
    }

private:
    struct Ctx {
        GameCore& game; Simulation& sim;
        Year& year; Satiety& sat; Trail& trail; Hibernation& hib; DenJob& job; Den* den;
        Entity bear; i64 tick, rate;
        i64 x = 0, z = 0;
        i64 surge = 0;                                    // this tick's flood rise, mm (= NEREID map water rise)
        bool fishNear = false; i64 nearX = 0, nearZ = 0;  // the nearest shown salmon within 31 m
    };
    static i64& food(Ctx& c) { return c.sat.body.bodies.at(kBearBody).hunger; }
    static void tell(Ctx& c, const std::string& text, float seconds = 3.f) {
        c.game.postMessage(c.sim, 1, text, {}, seconds);
    }
    static bool sleeping(const Ctx& c) { return c.hib.sleepTicks > 0; }
    static bool playing(const Ctx& c) { return c.trail.started && !c.sat.lost; }
    static bool home(const Ctx& c) { return c.den && c.den->home(); }
    static const taiga::BearHold& hold(const Ctx& c) {
        static const taiga::BearHold none;
        const auto* h = c.sim.world().tryGetConst<taiga::BearHold>(c.bear);
        return h ? *h : none;
    }
    // stage 3 (taiga_family: Dynasty on the bear, Nature resource) and stage 4 (CampEffect, Skills on the bear);
    // their defaults when those modules are not loaded
    static i64 skill(Ctx& c, int id) {
        const auto* s = c.sim.world().tryGetConst<taiga::stage4::Skills>(c.bear);
        return s ? s->level[id] : 0;
    }
    static taiga::stage4::CampEffect camp(const Ctx& c) {
        const auto* e = c.sim.world().tryGetConst<taiga::stage4::CampEffect>(c.bear);
        return e ? *e : taiga::stage4::CampEffect{};
    }
    static i64 denHelpMilli(const Ctx& c) { return mm(camp(c).denHelp); }
    static i64 insulationMilli(const Ctx& c) { return i64(camp(c).insulation) * 1000; }
    static const taiga::stage3::Dynasty& dynasty(const Ctx& c) { return taiga::stage3::dynasty(c.sim.world(), c.bear); }

    // ---- satiety: survival-ecology body, stepped once a second; meals and losses apply at once
    static void eat(Ctx& c, i64 amount) {
        const i64 next = food(c) + amount;
        c.sat.overflow += std::max<i64>(0, next - mech::kSurvivalMeterMax);
        food(c) = std::clamp<i64>(next, 0, mech::kSurvivalMeterMax);
    }

    static void feed(Ctx& c) {
        i64 add = 0, loss = 0;   // the bear's SatietyInbox (stage 3 prey and bites, stage 4 cache meals), milli %
        if (auto* in = c.sim.world().tryGet<SatietyInbox>(c.bear)) { add = in->add; loss = in->loss; in->add = 0; in->loss = 0; }
        if (c.sat.lost) return;
        if (add > 0) { eat(c, add); c.sat.mealUntil = c.tick + seconds(kMealS10, c.rate); }
        if (loss > 0) food(c) = std::max<i64>(0, food(c) - loss);
        if (!playing(c) || sleeping(c) || c.tick % c.rate != 0) return;
        const bool winter = c.year.season == kWinter;
        // dynasty.js conditions(): s.drain from taiga_family (winters, drought, early frost), 1 without it; halved resting
        const i64 family = mmRound(dynasty(c).drain);
        const i64 drain = (family > 0 ? family : 1000) / (camp(c).resting ? 2 : 1);
        const auto cfg = bearSurvivalConfig(winter, drain);
        mech::SurvivalInput in;
        in.bodies[kBearBody].exertionMilli = bearExertion(cfg, c.trail.moving ? 1000 : 0, 0, drain, skill(c, taiga::stage4::kSkillStamina));
        mech::stepSurvival(cfg, c.sat.body, c.sat.body.lastTick + 1, in);
        if (food(c) <= 0) c.sat.lost = 1;
    }

    // ---- main.js winterScene(): the weather preview. The cursor runs 0..1 over 30 s; calendar time t = cursor * 84 - 3
    // units: autumn at 180 + t (the frost starts at 180), winter at t - 60 from t = 60. No hunger, no losing, no den.
    static i64 lapseTicks(i64 rate) { return 30 * rate; }
    static void preview(Ctx& c, WeatherPreview& pv) {
        if (!pv.placed) {   // the pond view (winterScene: x 60.9, z 26)
            pv.placed = true;
            taiga::hero::place(c.game, c.sim, taiga::site::Frame::of(c.game), c.bear, Real::fromRatio(609, 10), Real::fromInt(26),
                               Real{}, false);
            c.x = 60900; c.z = 26000;
            c.trail.lastX = c.x; c.trail.lastZ = c.z;
        }
        const i64 length = lapseTicks(c.rate);
        if (pv.playing && ++pv.at >= length) { pv.at = length; pv.playing = false; }
        c.trail.started = true;
        c.sat.lost = 0;
        food(c) = mech::kSurvivalMeterMax;   // hud = () => hunt.state.food = 100
        const i64 t = pv.at * 84000 / length - 3000;   // milli calendar units
        auto& y = c.year;
        y.season = t < 60000 ? kAutumn : kWinter;
        const i64 elapsed = t < 60000 ? 180000 + t : t - 60000;
        y.seasonTicks = elapsed * settings(c).secondsPerUnit * c.rate / 1000;
        c.hib.sleepTicks = 0;
    }

    // ---- the year: world-calendar season clock, hibernation
    static YearState yearState(const Ctx& c) { return {int(c.year.season), c.year.seasonTicks, c.year.years, c.hib.sleepTicks, home(c)}; }
    static YearSettings settings(const Ctx& c) { YearSettings s; s.tickRate = c.rate; return s; }

    static void yearStep(Ctx& c) {
        auto& y = c.year;
        if (!playing(c)) return;
        if (c.hib.sleepTicks > 0) {
            if (--c.hib.sleepTicks == 0) {
                y.season = kSpring; y.seasonTicks = 0; y.years += 1;
                const i64 cost = sleepCost(c) - insulationMilli(c);
                food(c) = std::max(kSleepFloor, food(c) - std::max<i64>(0, cost));
                tell(c, "Наступила весна");
            }
            return;
        }
        y.seasonTicks += 1;
        const auto s = settings(c);
        const i64 length = i64(wcal::calendarTickOf(kSeasonUnits[size_t(y.season)] * wcal::kMinutesPerDay, calendarConfig(s)));
        if (y.seasonTicks >= length) {
            y.seasonTicks -= length;
            y.season = (y.season + 1) % 4;
            if (y.season == kWinter && !home(c)) c.sat.lost = 2;
            if (y.season == kSpring) { y.years += 1; tell(c, "Наступила весна"); }
            if (y.season == kWinter && home(c)) tell(c, "Пришла зима. Идите в берлогу и ложитесь спать", 5.f);
        }
    }

    // ---- the den: seasons.js camp() and den.js
    static std::pair<i64, i64> target(const Ctx& c) {
        if (!c.den) return {0, 0};
        return DenStage(c.den->stage) == DenStage::Gather ? std::pair{c.den->grassX, c.den->grassZ} : std::pair{c.den->workX, c.den->workZ};
    }
    static i64 reach(const Ctx& c) {
        switch (c.den ? DenStage(c.den->stage) : DenStage::Find) {
            case DenStage::Gather: return kGrassReachMm;
            case DenStage::Home: return kHomeReachMm;
            default: return kDenReachMm;
        }
    }
    static i64 distanceTo(const Ctx& c, std::pair<i64, i64> p) { return hypotMm(p.first - c.x, p.second - c.z); }

    // den.js place(site): the mound entity of type "den" carries the site (Den component)
    static void placeDen(Ctx& c, const dp::Site& site) {
        Den d;
        d.x = i64(std::llround(site.x * 1000)); d.z = i64(std::llround(site.z * 1000)); d.y = i64(std::llround(site.y * 1000));
        d.workX = i64(std::llround(site.workX * 1000)); d.workZ = i64(std::llround(site.workZ * 1000));
        d.grassX = i64(std::llround(site.grassX * 1000)); d.grassZ = i64(std::llround(site.grassZ * 1000));
        d.yaw = micro(site.yaw); d.roots = site.roots;
        d.stage = int32_t(DenStage::Dig);
        Vec3 p; p.x = metres(d.x - kOriginXMm); p.z = metres(d.z - kOriginZMm);
        p.y = c.game.groundHeight(c.sim, p);
        const Entity mound = c.game.spawn(c.sim, uint16_t(c.game.rules().findType("den")), 0, p);
        if (auto* u = c.sim.world().tryGet<Unit>(mound)) {
            // The entrance (+z of the model) faces back towards the work point.
            u->facing.x = ratio(-i64(std::llround(site.dx * 1000)), 1000); u->facing.z = ratio(-i64(std::llround(site.dz * 1000)), 1000);
            u->facing.y = Real{};
        }
        // world.js setDen: the mound is a circle of 1.09 m, .91 m high (engine ColliderShape, found through the unit hash)
        ColliderShape shape;
        shape.radius = ratio(109, 100); shape.height = ratio(91, 100);
        c.sim.world().add<ColliderShape>(mound, shape);
        c.den = &c.sim.world().add<Den>(mound, d);
    }

    // dynasty.js conditions(): s.sleepCost (18 + winters, + 10 in an early-frost year) from taiga_family, in %
    // before insulation; kSleepCost (18 %) without the family module
    static i64 sleepCost(Ctx& c) {
        const i64 family = i64(dynasty(c).sleepCost) * 1000;
        return family > 0 ? family : kSleepCost;
    }

    // ---- the den job (seasons.js update(): the request, the scripted walk to the cut, digging, grass, lining) ----
    // Doubles as in the JS, on stage 1's terrain; the walk drives the bear's controller pose (taiga::BearMotion on the bear).
    static DenLeg toMicro(const dp::Leg& l) {
        return {micro(l.x), micro(l.z), micro(l.endX), micro(l.endZ), micro(l.yaw), micro(l.angle), micro(l.duration)};
    }
    static dp::Leg fromMicro(const DenLeg& l) {
        return {unmicro(l.x), unmicro(l.z), unmicro(l.endX), unmicro(l.endZ), unmicro(l.yaw), unmicro(l.angle), unmicro(l.duration)};
    }
    static void startJob(Ctx& c, const dp::Path& path) {
        auto& j = c.job;
        j.a = toMicro(path.first);
        j.hasNext = path.hasNext;
        if (path.hasNext) j.b = toMicro(path.next);
        j.elapsed = 0; j.last = 0; j.arrived = false;
        j.state = 1;
    }
    static dp::Site siteOf(const Den& d) {
        dp::Site site;
        site.x = double(d.x) / 1000; site.z = double(d.z) / 1000; site.y = double(d.y) / 1000;
        site.workX = double(d.workX) / 1000; site.workZ = double(d.workZ) / 1000;
        site.yaw = unmicro(d.yaw); site.dx = std::cos(site.yaw); site.dz = -std::sin(site.yaw);
        site.roots = d.roots;
        site.grassX = double(d.grassX) / 1000; site.grassZ = double(d.grassZ) / 1000;
        return site;
    }
    // the player's stick this tick (main.js move = |turn| + |forward| > .13)
    static double stick(const Ctx& c) {
        if (sideCount<DirectControlPilot>(c.sim.world()) <= 1) return 0.0;   // seat entities (engine ECS-only E1.7)
        return sideOf<DirectControlPilot>(c.sim.world(), 1).input.moveMag / 1000.0;
    }

    static void den(Ctx& c) {
        auto& j = c.job;
        const bool request = j.request;
        j.request = false;
        taiga::geo::World* terrain = taiga::terrain(c.sim);
        auto* motion = c.sim.world().tryGet<taiga::BearMotion>(c.bear);
        double dig = 0, rake = 0, nose = 0;   // p.dig, p.rake, p.noseDown of this tick
        const auto publishPose = [&] {
            j.dig = i64(std::llround(dig * 1000));
            j.rake = i64(std::llround(std::fmod(rake, 2 * dp::kPi) * 1000));
            j.nose = i64(std::llround(nose * 1000));
            // p.working = !!job; building.js writes it only while the den does not work (construction.js update)
            const bool working = j.state != 0;
            if (working != j.working) {
                if (auto* hold = c.sim.world().tryGet<taiga::BearHold>(c.bear)) hold->working = working;
                j.working = working;
            }
        };
        if (c.sat.lost || !terrain || !motion) { j.state = 0; publishPose(); return; }
        auto& p = motion->ctl.p;
        auto& world = *terrain;
        const double dt = 1.0 / double(c.rate);
        const bool canSleep = c.year.season == kWinter;
        const i64 required = sleepCost(c) - insulationMilli(c) + kSleepMargin;
        const DenStage stage = c.den ? DenStage(c.den->stage) : DenStage::Find;
        const auto [tx, tz] = target(c);
        const bool ready = !c.den || std::hypot(p.x - tx / 1000.0, p.z - tz / 1000.0) <= reach(c) / 1000.0;
        const bool move = stick(c) > .13;
        if (j.state && move && !request) { j.state = 0; tell(c, "Остановились. Нажмите ещё раз, чтобы продолжить", 2.f); }
        if (request) {
            if (j.state) { j.state = 0; tell(c, "Работа приостановлена", 1.8f); }
            else if (!sleeping(c)) {
                if (p.hasClimb || taiga::geo::bankDistance(p.x, p.z) < .2) tell(c, "Сначала выйдите на сухую землю");
                else if (hold(c).hunting || hold(c).signal ||
                         c.sat.mealUntil > c.tick)
                    tell(c, "Дождитесь окончания действия");
                else if (!ready)
                    tell(c, stage == DenStage::Gather ? "Подойдите к траве на 2 м" : home(c) ? "Подойдите к берлоге на 1,9 м"
                                                                                             : "Идите по стрелке до входа. Копать можно с 6 м");
                else if (home(c)) {
                    if (canSleep) {
                        if (food(c) < required) tell(c, "Для спячки нужно " + std::to_string((required + 999) / 1000) + "% сытости");
                        else { c.hib.sleepTicks = seconds(31, c.rate); p.speed = 0; }
                    }
                } else {
                    const dp::Pose here{p.x, p.z, p.y, p.yaw};
                    if (!c.den) {
                        if (const auto site = dp::spot(world, here)) { placeDen(c, *site); c.trail.started = true; }
                        else tell(c, "Поищите сухой склон или корни большого дерева", 4.f);
                    }
                    if (c.den) {
                        const dp::Site site = siteOf(*c.den);
                        std::optional<dp::Path> path;
                        if (DenStage(c.den->stage) == DenStage::Gather) {
                            if (const auto leg = dp::approach(world, here, site.grassX, site.grassZ, nullptr, false)) path = dp::Path{*leg, false, {}};
                        } else path = dp::denPath(world, here, site);
                        if (!path) tell(c, DenStage(c.den->stage) == DenStage::Gather ? "Обойдите траву с другой стороны"
                                                                                      : "Путь закрыт. Обойдите препятствие и нажмите ещё раз", 4.f);
                        else { startJob(c, *path); p.speed = 0; p.turn = 0; }
                    }
                }
            }
        }
        if (j.state && c.den) {
            Den& d = *c.den;
            j.elapsed += micro(dt);
            const dp::Leg leg = fromMicro(j.a);
            const double t = dp::smooth(0, leg.duration, unmicro(j.elapsed));
            if (!j.arrived) {
                const double x = dp::mix(leg.x, leg.endX, t), z = dp::mix(leg.z, leg.endZ, t);
                p.phase += (std::hypot(x - p.x, z - p.z) + std::abs(leg.angle * (t - unmicro(j.last))) * .37) / 1.247;
                p.x = x; p.z = z; p.yaw = leg.yaw + leg.angle * t;
                j.last = micro(t); j.arrived = t == 1; p.aligning = true;
                if (t == 1 && j.hasNext) {   // job = job.next
                    j.a = j.b;
                    j.hasNext = false; j.elapsed = 0; j.last = 0; j.arrived = false;
                }
            } else {
                // family helpers (stage 4, village.js camp.help): dig and lining go (1 + help) times faster
                const i64 help = stage == DenStage::Gather ? 0 : std::max<i64>(0, denHelpMilli(c));
                auto progress = [&](i64& value, i64 s10) {
                    value = std::min<i64>(1000000, value + 1000000 * 10 * (1000 + help) / (s10 * c.rate * 1000));
                    return double(value) / 1e6;
                };
                if (stage == DenStage::Dig) {
                    const double q = progress(d.dig, 72), strokes = q * 18;
                    rake = strokes * dp::kPi;
                    dig = dp::smooth(0, .04, q) * (1 - dp::smooth(.94, 1, q));
                    nose = dig * (.65 + .22 * std::sin(2 * rake - .7));
                    if (i64(strokes) > d.strokes) { d.strokes = i64(strokes); d.scoops += 1; }
                    if (q >= 1) { d.stage = int32_t(DenStage::Gather); j.state = 0; tell(c, "Нора выкопана. Соберите сухую траву по стрелке", 4.f); }
                } else if (stage == DenStage::Gather) {
                    const double q = progress(d.collection, 13);
                    nose = std::sin(dp::kPi * q);
                    if (q >= 1) { d.stage = int32_t(DenStage::Line); j.state = 0; tell(c, "Отнесите траву ко входу в берлогу", 3.f); }
                } else if (stage == DenStage::Line) {
                    const double q = progress(d.lining, 36);
                    rake = q * dp::kPi * 8; dig = .77 * std::sin(dp::kPi * q); nose = .85 * std::pow(std::sin(dp::kPi * q), .46);
                    if (q >= 1) { d.stage = int32_t(DenStage::Home); j.state = 0; tell(c, "Берлога готова"); }
                }
            }
        }
        publishPose();
    }

    // ---- season cover for the terrain (engine terrain.cover, threshold mode): static per-cell thresholds written
    // once, one row of 16 m tiles a tick. The view draws snow = smooth(-.04, .91, taiga_snow - line) and ice =
    // smooth(-.059, .059, taiga_cold - edge) like the JS shaders; nothing here changes with the season. Bands of 4 rows,
    // from the middle of the map (where the bear starts) outwards: the whole 800 m map in 200 ticks.
    //   snow_line: world.js snowField() at the cell centre (wind noise, the trail, tree shade); the bank strip of
    //              footing()'s land factor raises it; 0 = no snow (water cells)
    //   ice_edge:  world.js freezePoint() / 1.27 on water cells under the ice top; 0 = never freezes
    // Band b is written at ticks b and b + 1 (idempotent), so the first band lands whether the first module tick is 0 or 1.
    static void cover(Ctx& c) {
        if (c.tick >= 1) coverBand(c, c.tick - 1);
        coverBand(c, c.tick);
    }
    static void coverBand(Ctx& c, i64 band) {
        const GridFieldsData* gf = gridFieldsData(c.sim.world());
        taiga::geo::World* terrain = taiga::terrain(c.sim);
        if (!gf || !terrain) return;
        const int lineField = gridFieldFind(*gf, "snow_line"), edgeField = gridFieldFind(*gf, "ice_edge");
        if (lineField < 0 && edgeField < 0) return;
        const auto& grid = c.game.state(c.sim).grid;
        const int W = grid.w, H = grid.h;
        constexpr int kRows = 4;
        const int bands = (H + kRows - 1) / kRows, mid = bands / 2;
        if (band >= bands || W <= 0) return;
        const i64 row = i64(band % 2 == 0 ? mid + band / 2 : mid - (band / 2 + 1)) * kRows;
        namespace geo = taiga::geo;
        const double ox = double(kOriginXMm) / 1000.0, oz = double(kOriginZMm) / 1000.0;
        const int r1 = std::min<int>(H, int(row) + kRows);
        // tree shade of world.js snowField(): per cell, the strongest shade of the trees around
        std::vector<float> shade(size_t(W) * size_t(r1 - row), 0.f);
        const int j0 = int(std::floor((oz + double(row)) / geo::kSpan)), j1 = int(std::floor((oz + double(r1) - 1e-9) / geo::kSpan));
        const int i0 = int(std::floor(ox / geo::kSpan)), i1 = int(std::floor((ox + double(W) - 1e-9) / geo::kSpan));
        for (int j = j0 - 1; j <= j1 + 1; ++j)
            for (int i = i0 - 1; i <= i1 + 1; ++i)
                for (const geo::Block* tree : terrain->patch(i, j, true).trees) {
                    const double r = 1 + tree->width * 2.7;   // metres (snowField works in half-metre steps: r = 2 * this)
                    const int cx0 = std::max(0, int(std::floor(tree->x - r - ox))), cx1 = std::min(W - 1, int(std::floor(tree->x + r - ox)));
                    const int cz0 = std::max<int>(int(row), int(std::floor(tree->z - r - oz))), cz1 = std::min(r1 - 1, int(std::floor(tree->z + r - oz)));
                    for (int cz = cz0; cz <= cz1; ++cz)
                        for (int cx = cx0; cx <= cx1; ++cx) {
                            const double d = std::hypot(ox + cx + .5 - tree->x, oz + cz + .5 - tree->z) / r;
                            const double sh = (tree->birch ? .14 : .29) * (1 - geo::smooth(.16, 1, d));
                            float& dst = shade[size_t(cz - row) * size_t(W) + size_t(cx)];
                            dst = std::max(dst, float(sh));
                        }
                }
        for (int cz = int(row); cz < r1; ++cz)
            for (int cx = 0; cx < W; ++cx) {
                const double x = ox + cx + .5, z = oz + cz + .5;
                const bool water = (grid.flags[size_t(grid.index(cx, cz))] & kCellWater) != 0;
                if (water) {
                    if (edgeField < 0) continue;
                    const double bed = geo::elevation(x, z), d = geo::bankDistance(x, z);
                    if (bed > geo::kIceTop || d > .68) continue;
                    const double edge = geo::freezePoint(x, z, d, std::abs(geo::channel(x, z)));
                    gridFieldWrite(c.sim, c.game, edgeField, cx, cz, 0, int32_t(std::clamp(std::lround(edge / 1.27 * 1000.0), 1L, 1000L)), 0);
                    continue;
                }
                if (lineField < 0) continue;
                const double path = 1 - geo::smooth(.1, 1.26, std::abs(z - geo::trail(x)));
                const double wind = .29 * geo::noise(.51 * x, .51 * z, 701) + .15 * geo::noise(1.37 * x, 1.37 * z, 702) + .08 * geo::noise(2.4 * x, 2.4 * z, 703);
                double line = geo::clamp(.37 + wind + .245 * path + shade[size_t(cz - row) * size_t(W) + size_t(cx)], .06, .82);
                // footing(): land = 1 above .72 m, else max(smooth(0, .92, bank), smooth(.515, .72, y))
                const double y = geo::elevation(x, z);
                const double land = y >= .72 ? 1 : std::max(geo::smooth(0, .92, geo::bankDistance(x, z)), geo::smooth(.515, .72, y));
                if (land <= .02) continue;
                line += (1 - land) * .95;   // a thin bank snows later (amount x land in JS)
                gridFieldWrite(c.sim, c.game, lineField, cx, cz, 0, int32_t(std::clamp(std::lround(line * 1000.0), 1L, 1000L)), 0);
            }
    }

    // ---- the river: flood surge (events.js: world.surge = .42 * smooth(0,20,t) * smooth(0,23,left) while a flood runs)
    static constexpr i64 kWaterLevelMm = 480;   // world.js water
    static i64 surgeMm(Ctx& c) {
        const auto n = taiga::stage3::nature(c.sim.world());
        if (n.incident != kIncidentFlood) return 0;
        const i64 t = mm(n.elapsed), left = mm(n.left);
        return 420 * smoothMilli(0, 20000, t) / 1000 * smoothMilli(0, 23000, left) / 1000;
    }
    static i64 groundMm(Ctx& c, i64 x, i64 z) {
        if (auto* t = taiga::terrain(c.sim)) return i64(std::llround(t->ground(double(x) / 1000.0, double(z) / 1000.0) * 1000.0));
        Vec3 p; p.x = metres(x - kOriginXMm); p.z = metres(z - kOriginZMm);
        return mm(c.game.groundHeight(c.sim, p));
    }
    // world.js flooded(): low banks under the raised water.
    static bool flooded(Ctx& c, i64 surge, i64 x, i64 z) {
        return surge > 0 && bankMm(x, z) < 3400 && groundMm(c, x, z) < kWaterLevelMm + surge;
    }
    static void river_(Ctx& c) {
        c.surge = surgeMm(c);
        lib::nereid::setMapWaterRise(c.sim.world(), ratio(c.surge, 1000));   // NEREID owns the level
        c.trail.wading = flooded(c, c.surge, c.x, c.z);
    }

    // ---- salmon: one persistent entity per fish (Salmon + mech::EcologyResourceNode), river ice, cooldown and
    // distance hide them (kUnitHidden); stage 3's hunt catches them, a simplified catch runs without taiga_wildlife.
    // Slots 0..28 are the resident fish, 29..48 the migrating shoal of a salmon run (wildlife.js addShoal).
    static constexpr int32_t kResident = 29, kShoal = 20;
    static bool deep(const Ctx&, i64 x, i64 z) { return bankMm(x, z) < -300; }

    // Where fish i swims next (one waypoint a second): circles round its pool where the water allows
    // (ids < 13 in the JS game), otherwise bursts back and forth along the channel; the shoal runs upstream (-z).
    static std::pair<i64, i64> waypoint(const Ctx& c, size_t i, i64 ax, i64 az, i64 fz, i64 second) {
        if (i >= kResident) {
            const i64 lane = i64((i - kResident) % 4) * 810 - 1215;
            const i64 nz = fz - 2350;
            if (deep(c, ax + lane, nz)) return {ax + lane, nz};
            return {ax + lane, az};   // wrap behind the player, as the JS shoal does
        }
        const i64 r = 2200 + i64(i % 4) * 780, step = (second + i64(i) * 3) % 8;
        bool ring = true;
        for (int q = 0; q < 8 && ring; ++q) {
            const Dir d = direction(q * 4);
            ring = deep(c, ax + d.dx * r / 1000, az + d.dz * r * 78 / 100000);
        }
        if (ring) {
            const Dir d = direction(int(step) * 4);
            return {ax + d.dx * r / 1000, az + d.dz * r * 78 / 100000};
        }
        const i64 dz = (second + i64(i)) % 2 ? 3000 : -3000;
        return deep(c, ax, az + dz) ? std::pair{ax + 1110 * sinMilli(second * 510 + i64(i) * 3130) / 1000, az + dz} : std::pair{ax, az};
    }

    // journeys.js pressure(areas, pt, true): the strongest fishing load around a point, fading from 27 to 46 m
    // (stage 4's hunt_area entities, journeys/Components.h HuntArea, at their Transform).
    static Real fishPressure(const Ctx& c, const Vec3& at) {
        Real peak{};
        c.sim.world().eachExistingConst<taiga::stage4::HuntArea>([&](Entity e, const taiga::stage4::HuntArea& a) {
            const auto* t = c.sim.world().tryGetConst<Transform>(e);
            if (!t || !a.fish) return;
            const Real dx = t->pos.x - at.x, dz = t->pos.z - at.z;
            const Real d = aiverse::fxSqrt(dx * dx + dz * dz);
            if (d < Real::fromInt(46)) peak = aiverse::fxMax(peak, a.load * aiverse::fxMin(Real::fromInt(1), (Real::fromInt(46) - d) / 19));
        });
        return peak;
    }

    static Entity spawnSalmon(Ctx& c, int32_t slot, i64 x, i64 z, i64 freeze, bool resident) {
        const int type = c.game.rules().findType("salmon");
        Vec3 p; p.x = metres(x - kOriginXMm); p.z = metres(z - kOriginZMm);
        p.y = c.game.groundHeight(c.sim, p);
        const Entity e = c.game.spawn(c.sim, uint16_t(type), 0, p);
        auto& w = c.sim.world();
        Salmon s; s.slot = slot; s.anchorX = x; s.anchorZ = z; s.freeze = freeze;
        w.add<Salmon>(e, s);
        w.add<SalmonCatch>(e);
        auto n = fishNode(i64(slot) + 1, c.rate);
        if (!resident) { n.regrowPerPeriod = 0; n.amount = 0; }
        w.add<mech::EcologyResourceNode>(e, n);
        if (auto* u = w.tryGet<Unit>(e)) u->flags |= kUnitHidden;
        return e;
    }
    // Salmon lie in the deeper water, at least 7 m apart, up to 29 of them (the JS shoal) in map order.
    static void seed(Ctx& c) {
        bool any = false;
        c.sim.world().each<Salmon>([&](Entity, Salmon&) { any = true; });
        if (any) return;
        const auto water = waterOf(c.game);
        std::vector<std::pair<i64, i64>> picked;
        for (int cz = 0; cz < water.height(); ++cz)
            for (int cx = 0; cx < water.width(); ++cx) {
                const i64 bank = water.cellBankMm(cx, cz);
                if (bank > -1000) continue;
                const i64 x = water.centreXMm(cx), z = water.centreZMm(cz);
                bool near = false;
                for (auto [px, pz] : picked) near = near || hypotMm(px - x, pz - z) < 7000;
                if (near) continue;
                picked.push_back({x, z});
            }
        const size_t stride = std::max<size_t>(1, (picked.size() + 28) / 29);
        int32_t slot = 0;
        for (size_t i = 0; i < picked.size() && slot < kResident; i += stride) {
            const auto [x, z] = picked[i];
            const i64 grain = i64((uint64_t(x) * 2654435761u ^ uint64_t(z) * 40503u) % 48);
            spawnSalmon(c, slot++, x, z, freezePointMilli(-bankMm(x, z), grain), true);
        }
    }
    // the salmon entities in slot order (deterministic: slot, not pool order)
    static std::vector<Entity> shoalOf(Ctx& c) {
        std::vector<std::pair<int32_t, Entity>> all;
        c.sim.world().each<Salmon>([&](Entity e, Salmon& s) { all.push_back({s.slot, e}); });
        std::sort(all.begin(), all.end(), [](const auto& l, const auto& r) { return l.first < r.first; });
        std::vector<Entity> out;
        for (const auto& [s, e] : all) out.push_back(e);
        return out;
    }

    static void salmon(Ctx& c) {
        auto& w = c.sim.world();
        seed(c);
        const Climate cl = climate(yearState(c), settings(c));
        const bool run = taiga::stage3::nature(c.sim.world()).incident == kIncidentSalmon;
        // A salmon run brings a shoal into the river near the bear (within 34 m), it leaves when the run ends.
        bool shoalIn = false;   // the shoal of a salmon run is in the river
        for (Entity e : shoalOf(c)) { const auto& s = w.get<Salmon>(e); shoalIn = shoalIn || (s.slot >= kResident && s.active); }
        if (run && !shoalIn) {
            std::vector<std::pair<i64, std::pair<i64, i64>>> cells;
            for (i64 dz = -34000; dz <= 34000; dz += 1000)
                for (i64 dx = -34000; dx <= 34000; dx += 1000) {
                    const i64 x = c.x + dx, z = c.z + dz;
                    if (bankMm(x, z) > -1000) continue;
                    auto centre = [](i64 v, i64 origin) { const i64 m = v - origin; return origin + (m >= 0 ? m / 1000 : (m - 999) / 1000) * 1000 + 500; };
                    cells.push_back({hypotMm(dx, dz), {centre(x, kOriginXMm), centre(z, kOriginZMm)}});
                }
            std::stable_sort(cells.begin(), cells.end(), [](const auto& l, const auto& rr) { return l.first < rr.first; });
            std::vector<Entity> shoal;
            for (Entity e : shoalOf(c)) if (w.get<Salmon>(e).slot >= kResident) shoal.push_back(e);
            int32_t slot = kResident;
            std::vector<std::pair<i64, i64>> placedAt;
            for (const auto& [d, p] : cells) {
                if (slot >= kResident + kShoal) break;
                bool near = false;
                for (auto [px, pz] : placedAt) near = near || hypotMm(px - p.first, pz - p.second) < 2500;
                if (near) continue;
                placedAt.push_back(p);
                const i64 freeze = freezePointMilli(-bankMm(p.first, p.second), 0);
                const size_t k = size_t(slot - kResident);
                Entity e = k < shoal.size() ? shoal[k] : spawnSalmon(c, slot, p.first, p.second, freeze, false);
                auto& s = w.get<Salmon>(e);
                s.anchorX = p.first; s.anchorZ = p.second; s.freeze = freeze; s.active = true;
                auto& n = w.get<mech::EcologyResourceNode>(e);
                n.amount = 1; n.depletedAt = -1;
                if (auto* t = w.tryGet<Transform>(e)) {   // the shoal fish enters at its anchor
                    t->pos.x = metres(p.first - kOriginXMm); t->pos.z = metres(p.second - kOriginZMm);
                    t->pos.y = c.game.groundHeight(c.sim, t->pos);
                }
                ++slot;
            }
        } else if (!run && shoalIn) {
            for (Entity e : shoalOf(c))
                if (auto& s = w.get<Salmon>(e); s.slot >= kResident) { s.active = false; w.get<mech::EcologyResourceNode>(e).amount = 0; }
        }

        const std::vector<Entity> fish = shoalOf(c);
        // Ecology resource step over the salmon's own nodes: harvests of this tick, then regrowth after the cooldown.
        mech::EcologyResourceState nodes;
        for (Entity e : fish) mech::ecologyAddResource(nodes, w.get<mech::EcologyResourceNode>(e));
        nodes.lastTick = c.tick - 1; nodes.initialized = c.tick > 0;   // stepped every tick
        mech::EcologyResourceInput input;

        const i64 hx = c.trail.headX, hz = c.trail.headZ;
        const i64 surge = c.surge;
        const bool canFish = playing(c) && !sleeping(c) && c.trail.moving && c.sat.mealUntil <= c.tick && c.job.state == 0
                             && !hold(c).hunting
                             && (food(c) <= kFullMilli || c.sat.fish == 0 || dynasty(c).sharing)
                             && (bankMm(c.x, c.z) <= 940 || c.trail.wading);
        const i64 second = c.tick / c.rate;
        // Stage 3's hunt (wildlife.js catchAt/advanceHunt for fish) catches them when taiga_wildlife is loaded:
        // it holds one (SalmonCatch.held), bites at .48 s (SalmonCatch.bite, counted here), and on release
        // after a bite the salmon hides and starts its cooldown. Without it the simplified catch below runs.
        const bool shared = loaded(c.game, "taiga_wildlife");
        Entity released = kNullEntity, inMouth = kNullEntity;
        for (Entity e : fish) {
            auto& s = w.get<Salmon>(e);
            s.food = run ? kSalmonRunFood : kFishFood;
            auto& inbox = w.get<SalmonCatch>(e);
            if (inbox.bite) { inbox.bite = false; c.sat.fish += 1; s.bitten = true; }
            const bool inJaws = shared && inbox.held;
            if (inJaws) inMouth = e;
            if (s.held && !inJaws) {   // released: after a bite it hides and starts its cooldown
                if (s.bitten) { released = e; input.harvests.push_back({w.get<mech::EcologyResourceNode>(e).id, 1, 1}); }
                s.bitten = false;
            }
            s.held = inJaws;
        }
        Entity caught = kNullEntity;
        i64 nearest = 31000, nearX = 0, nearZ = 0;
        for (Entity e : fish) {
            if (e == inMouth) continue;   // in the bear's jaws: stage 3 moves it
            const auto& s = w.get<Salmon>(e);
            const auto& n = w.get<mech::EcologyResourceNode>(e);
            auto* u = w.tryGet<Unit>(e);
            const auto* t = w.tryGet<Transform>(e);
            if (!u || !t) continue;
            const i64 fishX = mm(t->pos.x) + kOriginXMm, fishZ = mm(t->pos.z) + kOriginZMm;
            const i64 iceHere = iceMilli(cl.ice, bankMm(s.anchorX, s.anchorZ), s.freeze);
            // wildlife.js: visible when off cooldown, under open water deeper than .18 m and within 31 m of the bear
            // wildlife.js "fished": four of every five fish leave a fished-out pool (not during a salmon run)
            const bool fished = s.slot % 5 != 0 && !run &&
                                fishPressure(c, t->pos) > Real::fromRatio(175 + 49 * int64_t(s.slot % 5), 100);
            const bool visible = !fished && n.amount > 0 && e != released && fishVisible(iceHere)
                                 && groundMm(c, s.anchorX, s.anchorZ) < kWaterLevelMm + surge - 180 && hypotMm(fishX - c.x, fishZ - c.z) < 31000;
            const bool hidden = (u->flags & kUnitHidden) != 0;
            if (!visible) {
                if (!hidden) {   // hidden fish return to their pool
                    u->flags |= kUnitHidden;
                    c.game.orderUnits(c.sim, {e}, kCmdStop, t->pos);
                }
                continue;
            }
            if (hidden) u->flags &= uint16_t(~kUnitHidden);
            if ((c.tick + i64(s.slot)) % c.rate == 0) {
                const auto [wx, wz] = waypoint(c, size_t(s.slot), s.anchorX, s.anchorZ, fishZ, second);
                Vec3 q; q.x = metres(wx - kOriginXMm); q.z = metres(wz - kOriginZMm);
                c.game.orderUnits(c.sim, {e}, kCmdMove, q);
            }
            const i64 d = hypotMm(fishX - c.x, fishZ - c.z);
            if (d < nearest) { nearest = d; nearX = fishX; nearZ = fishZ; }
            if (caught != kNullEntity || !canFish || shared) continue;
            if (!inSwipe(c.x, c.z, hx, hz, fishX, fishZ, skill(c, taiga::stage4::kSkillHunting))) continue;
            const i64 midX = (c.x * 3 + fishX * 7) / 10, midZ = (c.z * 3 + fishZ * 7) / 10;
            if (iceMilli(cl.ice, bankMm(midX, midZ), freezePointMilli(-bankMm(midX, midZ), 0)) > 240) continue;
            caught = e;
            input.harvests.push_back({n.id, 1, 1});
        }
        c.trail.fishNear = nearest < 31000;
        c.trail.nearX = nearX; c.trail.nearZ = nearZ;
        if (mech::stepEcologyResources(nodes, c.tick, input)) {
            for (Entity e : fish) {
                auto& n = w.get<mech::EcologyResourceNode>(e);
                n = nodes.nodes.at(n.id);
            }
        }
        if (released != kNullEntity)
            if (auto* u = w.tryGet<Unit>(released)) u->flags |= kUnitHidden;
        if (caught != kNullEntity && w.get<mech::EcologyResourceNode>(caught).amount == 0) {
            if (auto* u = w.tryGet<Unit>(caught)) u->flags |= kUnitHidden;
            const i64 before = food(c);
            eat(c, run ? kSalmonRunFood : kFishFood);
            c.sat.fish += 1;
            c.sat.mealUntil = c.tick + seconds(kMealS10, c.rate);
            tell(c, "Лосось   +" + std::to_string((food(c) - before + 500) / 1000) + "% сытости", 2.5f);
            SimEvent ev; ev.type = kEvNative; ev.value = 1; ev.player = 1; ev.a = c.bear;   // presentation: the bear caught a salmon
            ev.pos.x = metres(c.x - kOriginXMm); ev.pos.z = metres(c.z - kOriginZMm);
            c.sim.emit(ev);
        }
    }

    // ---- losing: starvation or a winter without a den ends the bear
    static void lose(Ctx& c) {
        if (!c.sat.lost || c.sat.lostTold) return;
        c.sat.lostTold = true;
        tell(c, c.sat.lost == 1 ? "Медведь не пережил голод" : "Зима пришла без укрытия", 8.f);
        if (auto* u = c.sim.world().tryGet<Unit>(c.bear)) u->hp = Real{};
    }

    // Outward state lives in this module's components (Components.h) and in stage 1's BearHold.meal and WorldFrost;
    // the trigger variables set here are the HUD's (rules.json overlays), display only.
    static void publish(Ctx& c) {
        auto set = [&](const char* name, i64 value) { c.game.setVar(c.sim, name, Real::fromInt(value)); };
        const auto ys = yearState(c);
        const auto s = settings(c);
        auto& y = c.year;
        Den* d = c.den;
        const DenStage stage = d ? DenStage(d->stage) : DenStage::Find;
        const Climate cl = climate(ys, s);
        y.cold = cl.ice; y.snowpack = cl.snowpack; y.snowfall = cl.snow;
        if (d) {
            d->shelter = home(c) && hypotMm(d->workX - c.x, d->workZ - c.z) <= 2000;
            // the den hooks of stage 4's family helpers (village.js camp.activity())
            const bool working = c.job.state && c.job.arrived && (stage == DenStage::Dig || stage == DenStage::Line);
            d->activity = working ? (stage == DenStage::Dig ? 1 : 2) : 0;
        }
        // stage 1's controller: the meal hold (JS state.meal, seconds) and the season's ground (world.setFrost, surge)
        if (auto* hold = c.sim.world().tryGet<taiga::BearHold>(c.bear)) hold->meal = double(std::max<i64>(0, c.sat.mealUntil - c.tick)) / double(c.rate);
        if (auto* frost = c.sim.world().resource<taiga::WorldFrost>()) {
            frost->cold = double(cl.ice) / 1000.0; frost->snow = double(cl.snowpack) / 1000.0; frost->surge = double(c.surge) / 1000.0;
        }
        // HUD
        set("taiga_lost", c.sat.lost);
        set("taiga_season", y.season);
        set("taiga_winter", y.winter());
        set("taiga_sleeping", sleeping(c));
        set("taiga_sleep_ms", c.hib.sleepTicks * 1000 / c.rate);   // seasons.js cal.sleep: the night veil fades by it
        if (const auto* pv = c.sim.world().resourceConst<WeatherPreview>(); pv && pv->on) {
            const i64 length = lapseTicks(c.rate), t = pv->at * 84000 / length - 3000;
            set("taiga_preview", 1);
            set("taiga_preview_at", pv->at * 1000 / length);
            set("taiga_preview_playing", pv->playing);
            set("taiga_preview_phase", t < 2000 ? 0 : t < 27000 ? 1 : t < 53000 ? 2 : 3);   // Поздняя осень .. Зима
        } else {
            set("taiga_preview", 0);
        }
        set("taiga_fish", c.sat.fish);
        set(hud::foodPct, (food(c) + 999) / 1000);
        set(hud::lowFood, food(c) < 24000);
        const i64 left = remainingSeconds(ys, s);
        set(hud::minutes, left / 60); set(hud::tens, left % 60 / 10); set(hud::ones, left % 10);
        set(hud::urgent, left <= 60 && !home(c) && y.season == kAutumn);
        set(hud::denStage, d ? i64(stage) : 0);
        set(hud::denJob, c.job.state);
        set(hud::denDist, d ? (distanceTo(c, target(c)) + 500) / 1000 : 0);
        const i64 pct = !d ? 0 : stage == DenStage::Dig ? d->dig : stage == DenStage::Gather ? d->collection : d->lining;
        set(hud::denPct, pct / 10000);
        // Snow and ice are PHYSIS state (map physis.snowIce "external": this module is their one writer); the
        // flood surge is the NEREID map water rise. The terrain cover and the water draw from them.
        if (physis::externalSnowIce(c.sim.world())) {
            physis::Sample now{};   // written when PHYSIS differs (it holds the value; nothing kept here)
            const Real snow = ratio(cl.snowpack, 1000), ice = ratio(cl.ice, 1000);
            if (!physis::sample(c.sim.world(), 0, 0, now) || now.surface.snowpack != snow || now.surface.ice != ice)
                physis::writeSnowIce(c.sim.world(), snow, ice);
        }
        shareDen(c);
    }
    // The den in stage 1's world (collision, the earthwork the bear walks on): world.setDen as in den.js, only on change.
    static void shareDen(Ctx& c) {
        taiga::geo::World* t = taiga::terrain(c.sim);
        if (!t) return;
        Den* d = c.den;
        const i64 key = d ? 1 + d->dig / 10000 : 0;   // 1 % steps of the dig
        if (!key) { if (t->den()) t->setDen(nullptr); return; }
        if (t->den() && key == d->shared) return;
        taiga::geo::DenSite site;
        site.x = double(d->x) / 1000.0; site.z = double(d->z) / 1000.0;
        site.y = double(groundMm(c, d->x, d->z)) / 1000.0;
        site.workX = double(d->workX) / 1000.0; site.workZ = double(d->workZ) / 1000.0;
        const double yaw = unmicro(d->yaw);
        site.dx = std::cos(yaw); site.dz = -std::sin(yaw);
        site.progress = double(d->dig) / 1000000.0;
        t->setDen(&site);
        d->shared = key;
    }
};
}  // namespace


std::unique_ptr<aiverse::game::NativeModule> createTaigaSurvival() { return std::make_unique<TaigaSurvival>(); }
