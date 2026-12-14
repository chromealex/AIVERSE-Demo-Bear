// taiga_survival: stage 2 of the AIVERSE port. The year (seasons, snow, river ice), satiety and its drain,
// hibernation, digging and lining the den, the salmon of the river and fishing them. Rules in SurvivalRules.h
// (world-calendar + survival-ecology), the shore in TaigaWater.h, the shared variables in TaigaBus.h.
//
// State: NativeState values / arrays only (rollback, saves and hashes come with them). Presentation: HUD overlays
// in rules.json read the trigger variables this module sets; messages go through GameCore::postMessage; the den
// mound and the salmon are ordinary rules types ("den", "salmon") spawned by this module.
#include "DenPath.h"
#include "SurvivalRules.h"
#include "TaigaBus.h"
#include "TaigaWater.h"
#include "../core/TaigaWorld.h"
#include "engine/game/Components.h"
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

// The shore distance of docs/world.js (geo::bankDistance, stage 1's 1:1 port; positive on land), world mm.
i64 bankMm(i64 x, i64 z) { return i64(std::llround(taiga::geo::bankDistance(double(x) / 1000.0, double(z) / 1000.0) * 1000.0)); }

// The shore: derived, immutable data of the map (its water cells), rebuilt only when the map's rows change. Keyed
// by the content of the rows, so it can never answer for another map; it holds no simulation state.
const taiga::TaigaWater& waterOf(GameCore& game, i64 originX, i64 originZ) {
    static uint64_t key = 0;
    static taiga::TaigaWater water;
    const Json& rows = game.mapData()["terrain"]["rows"];
    uint64_t h = 1469598103934665603ull ^ uint64_t(originX) * 31 ^ uint64_t(originZ) * 131;
    for (const auto& row : rows.items())
        for (char ch : row.str()) h = (h ^ uint8_t(ch)) * 1099511628211ull;
    if (h != key || water.empty()) {
        std::vector<std::string> r;
        for (const auto& row : rows.items()) r.push_back(row.str());
        water = taiga::TaigaWater(r, originX, originZ);
        key = h;
    }
    return water;
}

// Keys of the module's NativeState.
namespace k {
constexpr const char* bear = "bear";
constexpr const char* originX = "originX";     // world mm of map cell (0, 0)
constexpr const char* originZ = "originZ";
constexpr const char* lastX = "lastX";          // the bear a tick ago, world mm
constexpr const char* lastZ = "lastZ";
constexpr const char* headX = "headX";          // last heading while moving (mm per tick)
constexpr const char* headZ = "headZ";
constexpr const char* started = "started";
constexpr const char* lost = "lost";
constexpr const char* food = "food";            // survival meter 0..100000
constexpr const char* bodyStep = "bodyStep";    // stepSurvival tick counter
constexpr const char* overflow = "overflow";    // milli %, cumulative
constexpr const char* fish = "fish";
constexpr const char* mealUntil = "mealUntil";
constexpr const char* season = "season";
constexpr const char* seasonTicks = "seasonTicks";
constexpr const char* years = "years";
constexpr const char* sleepTicks = "sleepTicks";
constexpr const char* home = "home";
constexpr const char* request = "request";      // the den button was pressed
constexpr const char* stage = "stage";          // DenStage
constexpr const char* placed = "placed";
constexpr const char* siteX = "siteX"; constexpr const char* siteZ = "siteZ"; constexpr const char* siteY = "siteY";
constexpr const char* workX = "workX"; constexpr const char* workZ = "workZ";
constexpr const char* grassX = "grassX"; constexpr const char* grassZ = "grassZ";
constexpr const char* roots = "roots";
constexpr const char* dig = "dig";              // progress, micro (0..1e6)
constexpr const char* collection = "collection";
constexpr const char* lining = "lining";
constexpr const char* job = "job";              // 0 none, 1 walking to the work point, 2 working
constexpr const char* jobX = "jobX"; constexpr const char* jobZ = "jobZ";
constexpr const char* denEntity = "denEntity";
constexpr const char* fishTick = "fishTick";    // last stepEcologyResources tick
// arrays (one entry per salmon)
constexpr const char* fx = "fishX"; constexpr const char* fz = "fishZ"; constexpr const char* ffreeze = "fishFreeze";
constexpr const char* fent = "fishEntity"; constexpr const char* famount = "fishAmount"; constexpr const char* fdepleted = "fishDepleted";
}  // namespace k

// Trigger variables of the HUD (rules.json "overlays"), besides the TaigaBus ones.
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

// Reads a value of the module's state; a key that was never written reads as 0 (no exceptions on the web build).
int64_t get(const std::map<std::string, int64_t>& values, const char* key) {
    const auto it = values.find(key);
    return it == values.end() ? 0 : it->second;
}

class TaigaSurvival final : public NativeModule {
public:
    void setup(GameCore& game, Simulation& sim, NativeState& state, const Json& config) const override {
        const std::string bear = config.getStr("bear", "bear");
        if (game.rules().findType(bear) < 0) throw std::runtime_error("native module 'taiga_survival': unknown bear type '" + bear + "'");
        for (const char* t : {"salmon", "den"})
            if (game.rules().findType(t) < 0) throw std::runtime_error(std::string("native module 'taiga_survival': rules type '") + t + "' is missing");
        auto& v = state.values;
        v["bearType"] = game.rules().findType(bear);
        v[k::originX] = mm(config.getFx("originX", Real{}));
        v[k::originZ] = mm(config.getFx("originZ", Real{}));
        v[k::bear] = int64_t(kNullEntity.packed());
        v[k::food] = kStartFood;
        v[k::season] = kAutumn;
        v[k::stage] = int(DenStage::Find);
        v[k::denEntity] = int64_t(kNullEntity.packed());

        // Salmon lie in the deeper water, at least 7 m apart, up to 29 of them (the JS shoal) in map order.
        const auto& water = waterOf(game, v[k::originX], v[k::originZ]);
        auto& xs = state.arrays[k::fx]; auto& zs = state.arrays[k::fz]; auto& fr = state.arrays[k::ffreeze];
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
        for (size_t i = 0; i < picked.size() && xs.size() < 29; i += stride) {
            const auto [x, z] = picked[i];
            const i64 grain = i64((uint64_t(x) * 2654435761u ^ uint64_t(z) * 40503u) % 48);
            xs.push_back(x); zs.push_back(z);
            fr.push_back(freezePointMilli(-bankMm(x, z), grain));
        }
        state.arrays[k::fent].assign(xs.size(), int64_t(kNullEntity.packed()));
        state.arrays[k::famount].assign(xs.size(), 1);
        state.arrays[k::fdepleted].assign(xs.size(), -1);
        (void)sim;
    }

    uint32_t hooks() const override { return kHookSpeed; }
    // world.js: wading through a flooded bank slows the bear to 46 %; hibernation holds it still.
    void unitSpeed(GameCore&, Simulation&, const NativeState& state, Entity e, Real&, Real& mul) const override {
        const auto& v = state.values;
        const auto bear = v.find(k::bear);
        if (bear == v.end() || Entity::fromPacked(uint64_t(bear->second)) != e) return;
        if (const auto f = v.find("flooded"); f != v.end() && f->second) mul = mul * Real::fromRatio(46, 100);
        if (const auto s = v.find(k::sleepTicks); s != v.end() && s->second > 0) mul = Real{};
    }

    static bool loaded(GameCore& game, const char* id) {
        for (const auto& m : game.native().ids()) if (m == id) return true;
        return false;
    }

    // "build_den" (stage 4's plan chose the den: construction.js sim.dig -> input.build) and "den" (scripts): the same
    // request as B. As in the JS the site is searched at the bear (seasons.js spot(world, p)); a point is ignored.
    bool scriptCommand(GameCore&, Simulation&, NativeState& state, const ScriptCommandDef& def, const Command&) const override {
        if (def.id != "den" && def.id != "build_den") return false;
        state.values[k::request] = 1;
        return true;
    }

    void tick(GameCore& game, Simulation& sim, NativeState& state) const override {
        auto& v = state.values;
        const i64 rate = sim.tickRate();
        const i64 tick = sim.tick();
        Entity bear = Entity::fromPacked(uint64_t(get(v, k::bear)));
        if (bear == kNullEntity || !sim.world().alive(bear)) {
            bear = taiga::findBear(game, sim);
            v[k::bear] = int64_t(bear.packed());
            if (bear == kNullEntity) return;
            const auto* t = sim.world().tryGet<Transform>(bear);
            if (!t) return;
            v[k::lastX] = mm(t->pos.x) + v[k::originX]; v[k::lastZ] = mm(t->pos.z) + v[k::originZ];
        }
        const auto* tr = sim.world().tryGet<Transform>(bear);
        if (!tr) return;
        // B (taiga_key_build, set by taiga_core): the den action once a site exists (seasons.js input.build). Before
        // that B opens stage 4's plan (main.js openPlan), which answers with build_den; without stage 4 it digs here.
        static const std::string buildKey = taiga::keyVar("build");
        // main.js routes keys to the plan while it is open and ignores the bear's keys under the field book / camp overview.
        const bool keysFree = !taiga::bus::flag(game, sim, taiga::bus::kPlanning) && !taiga::bus::flag(game, sim, taiga::bus::kModal);
        if (taiga::bus::flag(game, sim, buildKey.c_str()) && (v[k::placed] || !loaded(game, "taiga_construction"))) {
            if (keysFree) v[k::request] = 1;   // a press under the plan / a modal view is dropped, as in main.js
            game.setVar(sim, buildKey, Real{});
        }
        Ctx c{game, sim, state, bear, tick, rate};
        c.x = mm(tr->pos.x) + v[k::originX];
        c.z = mm(tr->pos.z) + v[k::originZ];
        const i64 stepX = c.x - v[k::lastX], stepZ = c.z - v[k::lastZ];
        c.moving = hypotMm(stepX, stepZ) * rate > 250;   // > 0.25 m/s
        if (c.moving) { v[k::headX] = stepX; v[k::headZ] = stepZ; }
        v[k::lastX] = c.x; v[k::lastZ] = c.z;
        if (c.moving && !v[k::lost]) v[k::started] = 1;

        cover(c);
        river(c);
        feed(c);
        year(c);
        den(c);
        salmon(c);
        lose(c);
        publish(c);
    }

private:
    struct Ctx {
        GameCore& game; Simulation& sim; NativeState& state; Entity bear; i64 tick, rate;
        i64 x = 0, z = 0; bool moving = false;
    };
    static void tell(Ctx& c, const std::string& text, float seconds = 3.f) {
        c.game.postMessage(c.sim, 1, text, {}, seconds);
    }
    static bool sleeping(const Ctx& c) { return get(c.state.values, k::sleepTicks) > 0; }
    static bool playing(const Ctx& c) {
        const auto& v = c.state.values;
        return get(v, k::started) && !get(v, k::lost);
    }
    static i64 skill(Ctx& c, const char* name) { return taiga::bus::get(c.game, c.sim, name).floorInt(); }

    // ---- satiety: survival-ecology body, stepped once a second; meals and losses apply at once
    static void eat(Ctx& c, i64 amount) {
        auto& v = c.state.values;
        const i64 next = v[k::food] + amount;
        v[k::overflow] += std::max<i64>(0, next - kSurvivalMeterMax());
        v[k::food] = std::clamp<i64>(next, 0, kSurvivalMeterMax());
    }
    static constexpr i64 kSurvivalMeterMax() { return mech::kSurvivalMeterMax; }

    static void feed(Ctx& c) {
        auto& v = c.state.values;
        const i64 add = mm(taiga::bus::take(c.game, c.sim, taiga::bus::kFoodAdd));      // % -> milli % = meter
        const i64 loss = mm(taiga::bus::take(c.game, c.sim, taiga::bus::kFoodLoss));
        if (v[k::lost]) return;
        if (add > 0) { eat(c, add); v[k::mealUntil] = c.tick + seconds(kMealS10, c.rate); }
        if (loss > 0) v[k::food] = std::max<i64>(0, v[k::food] - loss);
        if (!playing(c) || sleeping(c) || c.tick % c.rate != 0) return;
        const bool winter = v[k::season] == kWinter;
        // dynasty.js conditions(): s.drain from taiga_family (winters, drought, early frost), 1 without it; halved resting
        const i64 family = mmRound(taiga::bus::get(c.game, c.sim, taiga::bus::kDrain));
        const i64 drain = (family > 0 ? family : 1000) / (taiga::bus::flag(c.game, c.sim, taiga::bus::kResting) ? 2 : 1);
        const auto cfg = bearSurvivalConfig(winter, drain);
        mech::SurvivalState body;
        mech::survivalAddBody(cfg, body, kBearBody);
        auto& b = body.bodies.at(kBearBody);
        b.hunger = v[k::food];
        body.lastTick = v[k::bodyStep]; body.initialized = v[k::bodyStep] > 0;
        mech::SurvivalInput in;
        in.bodies[kBearBody].exertionMilli = bearExertion(cfg, c.moving ? 1000 : 0, 0, drain, skill(c, taiga::bus::kSkillStamina));
        if (mech::stepSurvival(cfg, body, v[k::bodyStep] + 1, in)) {
            v[k::bodyStep] = body.lastTick;
            v[k::food] = body.bodies.at(kBearBody).hunger;
        }
        if (v[k::food] <= 0) v[k::lost] = 1;
    }

    // ---- the year: world-calendar season clock, hibernation
    static YearState yearState(const NativeState& s) {
        const auto& v = s.values;
        return {int(get(v, k::season)), get(v, k::seasonTicks), get(v, k::years), get(v, k::sleepTicks), get(v, k::home) != 0};
    }
    static YearSettings settings(const Ctx& c) { YearSettings s; s.tickRate = c.rate; return s; }

    static void year(Ctx& c) {
        auto& v = c.state.values;
        if (!playing(c)) return;
        if (v[k::sleepTicks] > 0) {
            if (--v[k::sleepTicks] == 0) {
                v[k::season] = kSpring; v[k::seasonTicks] = 0; v[k::years] += 1;
                const i64 cost = sleepCost(c) - mm(taiga::bus::get(c.game, c.sim, taiga::bus::kInsulation));
                v[k::food] = std::max(kSleepFloor, v[k::food] - std::max<i64>(0, cost));
                tell(c, "Наступила весна");
            }
            return;
        }
        v[k::seasonTicks] += 1;
        const auto s = settings(c);
        const i64 length = i64(wcal::calendarTickOf(kSeasonUnits[size_t(v[k::season])] * wcal::kMinutesPerDay, calendarConfig(s)));
        if (v[k::seasonTicks] >= length) {
            v[k::seasonTicks] -= length;
            v[k::season] = (v[k::season] + 1) % 4;
            if (v[k::season] == kWinter && !v[k::home]) v[k::lost] = 2;
            if (v[k::season] == kSpring) { v[k::years] += 1; tell(c, "Наступила весна"); }
            if (v[k::season] == kWinter && v[k::home]) tell(c, "Пришла зима. Идите в берлогу и ложитесь спать", 5.f);
        }
    }

    // ---- the den: seasons.js camp() and den.js
    struct Terrain final : DenTerrain {
        Ctx& c;
        std::vector<std::pair<i64, i64>> trees, mature;   // world mm
        std::vector<std::pair<i64, i64>> stones;
        explicit Terrain(Ctx& ctx) : c(ctx) {
            const auto& v = c.state.values;
            auto collect = [&](const char* type, std::vector<std::pair<i64, i64>>& out) {
                const int id = c.game.rules().findType(type);
                if (id < 0) return;
                for (Entity e : c.game.unitsOf(c.sim, 0, id))
                    if (const auto* t = c.sim.world().tryGet<Transform>(e)) {
                        const i64 x = mm(t->pos.x) + get(v, k::originX), z = mm(t->pos.z) + get(v, k::originZ);
                        if (hypotMm(x - c.x, z - c.z) < 14000) out.push_back({x, z});
                    }
            };
            for (const char* t : {"pine_young", "pine", "pine_tall", "birch"}) collect(t, trees);
            for (const char* t : {"pine", "pine_tall"}) collect(t, mature);
            for (const char* t : {"rock", "boulder", "log", "den"}) collect(t, stones);
        }
        i64 heightMm(i64 x, i64 z) const override {
            if (auto* rt = taiga::runtime(c.sim)) return i64(std::llround(rt->world.ground(double(x) / 1000.0, double(z) / 1000.0) * 1000.0));
            const auto& v = c.state.values;
            Vec3 p; p.x = metres(x - get(v, k::originX)); p.z = metres(z - get(v, k::originZ));
            return mm(c.game.groundHeight(c.sim, p));
        }
        i64 bankMm(i64 x, i64 z) const override { return ::bankMm(x, z); }
        // den.js: obstacles from stage 1's world (world.near / distance, exact trunks, rocks, logs, stumps)
        bool blocked(i64 x, i64 z, i64 r) const override {
            if (auto* rt = taiga::runtime(c.sim)) {
                const double wx = double(x) / 1000.0, wz = double(z) / 1000.0;
                for (const taiga::geo::Block* o : rt->world.near(wx, wz))
                    if (taiga::geo::distance(*o, wx, wz) < double(r) / 1000.0) return true;
                return false;
            }
            for (const auto* list : {&trees, &stones})
                for (auto [ox, oz] : *list) if (hypotMm(ox - x, oz - z) < r + 300) return true;
            return false;
        }
        bool roots(i64 x, i64 z, i64 r) const override {
            if (auto* rt = taiga::runtime(c.sim)) {
                const double wx = double(x) / 1000.0, wz = double(z) / 1000.0;
                for (const taiga::geo::Block* o : rt->world.near(wx, wz))
                    if (o->kind == taiga::geo::Kind::Tree && o->width > .21 && taiga::geo::distance(*o, wx, wz) < double(r) / 1000.0) return true;
                return false;
            }
            for (auto [ox, oz] : mature) if (hypotMm(ox - x, oz - z) < r) return true;
            return false;
        }
    };

    static std::pair<i64, i64> target(const NativeState& s) {
        const auto& v = s.values;
        return DenStage(get(v, k::stage)) == DenStage::Gather ? std::pair{get(v, k::grassX), get(v, k::grassZ)}
                                                             : std::pair{get(v, k::workX), get(v, k::workZ)};
    }
    static i64 reach(const NativeState& s) {
        switch (DenStage(get(s.values, k::stage))) {
            case DenStage::Gather: return kGrassReachMm;
            case DenStage::Home: return kHomeReachMm;
            default: return kDenReachMm;
        }
    }
    static i64 distanceTo(const Ctx& c, std::pair<i64, i64> p) { return hypotMm(p.first - c.x, p.second - c.z); }

    // den.js place(site): the site in world mm (state), its yaw in micro-radians; the mound entity of type "den"
    static void placeDen(Ctx& c, const dp::Site& site) {
        auto& v = c.state.values;
        v[k::placed] = 1;
        v[k::siteX] = i64(std::llround(site.x * 1000)); v[k::siteZ] = i64(std::llround(site.z * 1000)); v[k::siteY] = i64(std::llround(site.y * 1000));
        v[k::workX] = i64(std::llround(site.workX * 1000)); v[k::workZ] = i64(std::llround(site.workZ * 1000));
        v[k::grassX] = i64(std::llround(site.grassX * 1000)); v[k::grassZ] = i64(std::llround(site.grassZ * 1000));
        v["siteYaw"] = micro(site.yaw); v[k::roots] = site.roots;
        v[k::stage] = int(DenStage::Dig);
        v["strokes"] = 0;
        Vec3 p; p.x = metres(v[k::siteX] - v[k::originX]); p.z = metres(v[k::siteZ] - v[k::originZ]);
        p.y = c.game.groundHeight(c.sim, p);
        const Entity mound = c.game.spawn(c.sim, uint16_t(c.game.rules().findType("den")), 0, p);
        v[k::denEntity] = int64_t(mound.packed());
        if (auto* u = c.sim.world().tryGet<Unit>(mound)) {
            // The entrance (+z of the model) faces back towards the work point.
            u->facing.x = ratio(-i64(std::llround(site.dx * 1000)), 1000); u->facing.z = ratio(-i64(std::llround(site.dz * 1000)), 1000);
            u->facing.y = Real{};
        }
    }

    // dynasty.js conditions(): s.sleepCost (18 + winters, + 10 in an early-frost year) from taiga_family, in %
    // before insulation; kSleepCost (18 %) without the family module
    static i64 sleepCost(Ctx& c) {
        const i64 family = mmRound(taiga::bus::get(c.game, c.sim, taiga::bus::kSleepCost));
        return family > 0 ? family : kSleepCost;
    }

    // ---- the den job (seasons.js update(): the request, the scripted walk to the cut, digging, grass, lining) ----
    // Doubles as in the JS, on stage 1's world; the walk writes the bear's controller pose (rt->bear.p) directly.
    static i64 micro(double x) { return i64(std::llround(x * 1e6)); }
    static double unmicro(i64 x) { return double(x) / 1e6; }
    static void storeLeg(NativeState& s, const char* tag, const dp::Leg& l) {
        auto& v = s.values; const std::string t = tag;
        v[t + "x"] = micro(l.x); v[t + "z"] = micro(l.z); v[t + "ex"] = micro(l.endX); v[t + "ez"] = micro(l.endZ);
        v[t + "yaw"] = micro(l.yaw); v[t + "ang"] = micro(l.angle); v[t + "dur"] = micro(l.duration);
    }
    static dp::Leg loadLeg(const NativeState& s, const char* tag) {
        const auto& v = s.values; const std::string t = tag;
        return {unmicro(get(v, (t + "x").c_str())), unmicro(get(v, (t + "z").c_str())), unmicro(get(v, (t + "ex").c_str())),
                unmicro(get(v, (t + "ez").c_str())), unmicro(get(v, (t + "yaw").c_str())), unmicro(get(v, (t + "ang").c_str())),
                unmicro(get(v, (t + "dur").c_str()))};
    }
    static void startJob(Ctx& c, const dp::Path& path) {
        auto& v = c.state.values;
        storeLeg(c.state, "jobA", path.first);
        v["jobNext"] = path.hasNext;
        if (path.hasNext) storeLeg(c.state, "jobB", path.next);
        v["jobElapsed"] = 0; v["jobLast"] = 0; v["jobArrived"] = 0;
        v[k::job] = 1;
    }
    static dp::Site siteOf(const NativeState& s) {
        const auto& v = s.values;
        dp::Site site;
        site.x = double(get(v, k::siteX)) / 1000; site.z = double(get(v, k::siteZ)) / 1000; site.y = double(get(v, k::siteY)) / 1000;
        site.workX = double(get(v, k::workX)) / 1000; site.workZ = double(get(v, k::workZ)) / 1000;
        site.yaw = unmicro(get(v, "siteYaw")); site.dx = std::cos(site.yaw); site.dz = -std::sin(site.yaw);
        site.roots = get(v, k::roots) != 0;
        site.grassX = double(get(v, k::grassX)) / 1000; site.grassZ = double(get(v, k::grassZ)) / 1000;
        return site;
    }
    // the player's stick this tick (main.js move = |turn| + |forward| > .13)
    static double stick(const Ctx& c) {
        const auto* st = c.sim.world().resource<DirectControlStore>();
        return st && st->pilots.size() > 1 ? st->pilots[1].input.moveMag / 1000.0 : 0.0;
    }

    static void den(Ctx& c) {
        auto& v = c.state.values;
        const bool request = v[k::request] != 0;
        v[k::request] = 0;
        auto* rt = taiga::runtime(c.sim);
        double dig = 0, rake = 0, nose = 0;   // p.dig, p.rake, p.noseDown of this tick
        const auto publish = [&] {
            c.game.setVar(c.sim, taiga::bus::kBearDig, ratio(i64(std::llround(dig * 1000)), 1000));
            c.game.setVar(c.sim, taiga::bus::kBearRake, ratio(i64(std::llround(std::fmod(rake, 2 * dp::kPi) * 1000)), 1000));
            c.game.setVar(c.sim, taiga::bus::kBearNose, ratio(i64(std::llround(nose * 1000)), 1000));
            // p.working = !!job; building.js writes it only while the den does not work (construction.js update)
            const i64 working = v[k::job] != 0;
            if (working != v["working"]) { c.game.setVar(c.sim, taiga::kVarWorking, Real::fromInt(working)); v["working"] = working; }
        };
        if (v[k::lost] || !rt) { v[k::job] = 0; publish(); return; }
        auto& p = rt->bear.p;
        auto& world = rt->world;
        const double dt = 1.0 / double(c.rate);
        const bool canSleep = v[k::season] == kWinter;
        const i64 required = sleepCost(c) - mm(taiga::bus::get(c.game, c.sim, taiga::bus::kInsulation)) + kSleepMargin;
        const DenStage stage = DenStage(v[k::stage]);
        const auto [tx, tz] = target(c.state);
        const bool ready = !v[k::placed] || std::hypot(p.x - tx / 1000.0, p.z - tz / 1000.0) <= reach(c.state) / 1000.0;
        const bool move = stick(c) > .13;
        if (v[k::job] && move && !request) { v[k::job] = 0; tell(c, "Остановились. Нажмите ещё раз, чтобы продолжить", 2.f); }
        if (request) {
            if (v[k::job]) { v[k::job] = 0; tell(c, "Работа приостановлена", 1.8f); }
            else if (!sleeping(c)) {
                if (p.hasClimb || taiga::geo::bankDistance(p.x, p.z) < .2) tell(c, "Сначала выйдите на сухую землю");
                else if (taiga::bus::flag(c.game, c.sim, taiga::bus::kHunting) || taiga::var(c.game, c.sim, taiga::kVarSignal) != 0 ||
                         v[k::mealUntil] > c.tick)
                    tell(c, "Дождитесь окончания действия");
                else if (!ready)
                    tell(c, stage == DenStage::Gather ? "Подойдите к траве на 2 м" : v[k::home] ? "Подойдите к берлоге на 1,9 м"
                                                                                           : "Идите по стрелке до входа. Копать можно с 6 м");
                else if (v[k::home]) {
                    if (canSleep) {
                        if (v[k::food] < required) tell(c, "Для спячки нужно " + std::to_string((required + 999) / 1000) + "% сытости");
                        else { v[k::sleepTicks] = seconds(31, c.rate); p.speed = 0; }
                    }
                } else {
                    const dp::Pose here{p.x, p.z, p.y, p.yaw};
                    if (!v[k::placed]) {
                        if (const auto site = dp::spot(world, here)) { placeDen(c, *site); v[k::started] = 1; }
                        else tell(c, "Поищите сухой склон или корни большого дерева", 4.f);
                    }
                    if (v[k::placed]) {
                        const dp::Site site = siteOf(c.state);
                        std::optional<dp::Path> path;
                        if (DenStage(v[k::stage]) == DenStage::Gather) {
                            if (const auto leg = dp::approach(world, here, site.grassX, site.grassZ, nullptr, false)) path = dp::Path{*leg, false, {}};
                        } else path = dp::denPath(world, here, site);
                        if (!path) tell(c, DenStage(v[k::stage]) == DenStage::Gather ? "Обойдите траву с другой стороны"
                                                                                     : "Путь закрыт. Обойдите препятствие и нажмите ещё раз", 4.f);
                        else { startJob(c, *path); p.speed = 0; p.turn = 0; }
                    }
                }
            }
        }
        if (v[k::job]) {
            v["jobElapsed"] += micro(dt);
            const dp::Leg leg = loadLeg(c.state, "jobA");
            const double t = dp::smooth(0, leg.duration, unmicro(v["jobElapsed"]));
            if (!v["jobArrived"]) {
                const double x = dp::mix(leg.x, leg.endX, t), z = dp::mix(leg.z, leg.endZ, t);
                p.phase += (std::hypot(x - p.x, z - p.z) + std::abs(leg.angle * (t - unmicro(v["jobLast"]))) * .37) / 1.247;
                p.x = x; p.z = z; p.yaw = leg.yaw + leg.angle * t;
                v["jobLast"] = micro(t); v["jobArrived"] = t == 1; p.aligning = true;
                if (t == 1 && v["jobNext"]) {   // job = job.next
                    storeLeg(c.state, "jobA", loadLeg(c.state, "jobB"));
                    v["jobNext"] = 0; v["jobElapsed"] = 0; v["jobLast"] = 0; v["jobArrived"] = 0;
                }
            } else {
                // family helpers (stage 4, village.js camp.help): dig and lining go (1 + help) times faster
                const i64 help = stage == DenStage::Gather ? 0 : std::max<i64>(0, mm(taiga::bus::get(c.game, c.sim, taiga::bus::kDenHelp)));
                auto progress = [&](const char* key, i64 s10) {
                    v[key] = std::min<i64>(1000000, v[key] + 1000000 * 10 * (1000 + help) / (s10 * c.rate * 1000));
                    return double(v[key]) / 1e6;
                };
                if (stage == DenStage::Dig) {
                    const double q = progress(k::dig, 72), strokes = q * 18;
                    rake = strokes * dp::kPi;
                    dig = dp::smooth(0, .04, q) * (1 - dp::smooth(.94, 1, q));
                    nose = dig * (.65 + .22 * std::sin(2 * rake - .7));
                    if (i64(strokes) > v["strokes"]) { v["strokes"] = i64(strokes); v["scoops"] += 1; }
                    if (q >= 1) { v[k::stage] = int(DenStage::Gather); v[k::job] = 0; tell(c, "Нора выкопана. Соберите сухую траву по стрелке", 4.f); }
                } else if (stage == DenStage::Gather) {
                    const double q = progress(k::collection, 13);
                    nose = std::sin(dp::kPi * q);
                    if (q >= 1) { v[k::stage] = int(DenStage::Line); v[k::job] = 0; tell(c, "Отнесите траву ко входу в берлогу", 3.f); }
                } else if (stage == DenStage::Line) {
                    const double q = progress(k::lining, 36);
                    rake = q * dp::kPi * 8; dig = .77 * std::sin(dp::kPi * q); nose = .85 * std::pow(std::sin(dp::kPi * q), .46);
                    if (q >= 1) { v[k::stage] = int(DenStage::Home); v[k::home] = 1; v[k::job] = 0; tell(c, "Берлога готова"); }
                }
            }
        }
        publish();
    }

    // ---- season cover for the terrain (engine terrain.cover, threshold mode): static per-cell thresholds written
    // once, one row of 16 m tiles a tick. The view draws snow = smooth(-.04, .91, taiga_snow - line) and ice =
    // smooth(-.059, .059, taiga_cold - edge) like the JS shaders; nothing here changes with the season. Bands of 4 rows,
    // from the middle of the map (where the bear starts) outwards: the whole 800 m map in 200 ticks.
    //   snow_line: world.js snowField() at the cell centre (wind noise, the trail, tree shade); the bank strip of
    //              footing()'s land factor raises it; 0 = no snow (water cells)
    //   ice_edge:  world.js freezePoint() / 1.27 on water cells under the ice top; 0 = never freezes
    static void cover(Ctx& c) {
        auto& v = c.state.values;
        GridFields* gf = c.game.gridFields();
        auto* rt = taiga::runtime(c.sim);
        if (!gf || !rt) return;
        const int lineField = gf->find("snow_line"), edgeField = gf->find("ice_edge");
        if (lineField < 0 && edgeField < 0) return;
        const auto& grid = c.game.state(c.sim).grid;
        const int W = grid.w, H = grid.h;
        constexpr int kRows = 4;
        const i64 band = v["coverRow"];
        const int bands = (H + kRows - 1) / kRows, mid = bands / 2;
        if (band >= bands || W <= 0) return;
        const i64 row = i64(band % 2 == 0 ? mid + band / 2 : mid - (band / 2 + 1)) * kRows;
        namespace geo = taiga::geo;
        const double ox = double(get(v, k::originX)) / 1000.0, oz = double(get(v, k::originZ)) / 1000.0;
        const int r1 = std::min<int>(H, int(row) + kRows);
        // tree shade of world.js snowField(): per cell, the strongest shade of the trees around
        std::vector<float> shade(size_t(W) * size_t(r1 - row), 0.f);
        const int j0 = int(std::floor((oz + double(row)) / geo::kSpan)), j1 = int(std::floor((oz + double(r1) - 1e-9) / geo::kSpan));
        const int i0 = int(std::floor(ox / geo::kSpan)), i1 = int(std::floor((ox + double(W) - 1e-9) / geo::kSpan));
        for (int j = j0 - 1; j <= j1 + 1; ++j)
            for (int i = i0 - 1; i <= i1 + 1; ++i)
                for (const geo::Block* tree : rt->world.patch(i, j, true).trees) {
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
                    gf->write(c.sim, edgeField, cx, cz, 0, int32_t(std::clamp(std::lround(edge / 1.27 * 1000.0), 1L, 1000L)), 0);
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
                gf->write(c.sim, lineField, cx, cz, 0, int32_t(std::clamp(std::lround(line * 1000.0), 1L, 1000L)), 0);
            }
        v["coverRow"] = band + 1;
    }

    // ---- the river: flood surge (events.js: world.surge = .42 * smooth(0,20,t) * smooth(0,23,left) while a flood runs)
    static constexpr i64 kWaterLevelMm = 480;   // world.js water
    static i64 surgeMm(Ctx& c) {
        namespace bus = taiga::bus;
        if (bus::get(c.game, c.sim, bus::kIncident).floorInt() != bus::kIncidentFlood) return 0;
        const i64 t = mm(bus::get(c.game, c.sim, bus::kIncidentTime)), left = mm(bus::get(c.game, c.sim, bus::kIncidentLeft));
        return 420 * smoothMilli(0, 20000, t) / 1000 * smoothMilli(0, 23000, left) / 1000;
    }
    static i64 groundMm(Ctx& c, i64 x, i64 z) {
        if (auto* rt = taiga::runtime(c.sim)) return i64(std::llround(rt->world.ground(double(x) / 1000.0, double(z) / 1000.0) * 1000.0));
        const auto& v = c.state.values;
        Vec3 p; p.x = metres(x - get(v, k::originX)); p.z = metres(z - get(v, k::originZ));
        return mm(c.game.groundHeight(c.sim, p));
    }
    // world.js flooded(): low banks under the raised water.
    static bool flooded(Ctx& c, i64 surge, i64 x, i64 z) {
        return surge > 0 && bankMm(x, z) < 3400 && groundMm(c, x, z) < kWaterLevelMm + surge;
    }
    static void river(Ctx& c) {
        auto& v = c.state.values;
        v["surge"] = surgeMm(c);
        v["flooded"] = flooded(c, v["surge"], c.x, c.z);
    }

    // ---- salmon: one renewable node per fish, river ice hides them, the moving bear catches them.
    // Slots 0..28 are the resident fish (setup), 29..48 the migrating shoal of a salmon run (wildlife.js addShoal).
    static constexpr size_t kResident = 29, kShoal = 20;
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

    static void salmon(Ctx& c) {
        auto& v = c.state.values;
        auto& a = c.state.arrays;
        auto& xs = a[k::fx]; auto& zs = a[k::fz]; auto& fr = a[k::ffreeze];
        auto& ent = a[k::fent]; auto& amount = a[k::famount]; auto& depleted = a[k::fdepleted];
        const int type = c.game.rules().findType("salmon");
        const Climate cl = climate(yearState(c.state), settings(c));
        const bool run = taiga::bus::get(c.game, c.sim, taiga::bus::kIncident).floorInt() == taiga::bus::kIncidentSalmon;
        if (xs.size() < kResident + kShoal) {   // grow old states to the full table (shoal slots start empty)
            const size_t n = kResident + kShoal;
            xs.resize(n, 0); zs.resize(n, 0); fr.resize(n, 1000);
            ent.resize(n, int64_t(kNullEntity.packed())); amount.resize(n, 0); depleted.resize(n, -1);
        }
        // A salmon run brings a shoal into the river near the bear (within 34 m), it leaves when the run ends.
        if (run && !v["shoal"]) {
            std::vector<std::pair<i64, std::pair<i64, i64>>> cells;
            for (i64 dz = -34000; dz <= 34000; dz += 1000)
                for (i64 dx = -34000; dx <= 34000; dx += 1000) {
                    const i64 x = c.x + dx, z = c.z + dz;
                    if (bankMm(x, z) > -1000) continue;
                    auto centre = [](i64 w, i64 origin) { const i64 m = w - origin; return origin + (m >= 0 ? m / 1000 : (m - 999) / 1000) * 1000 + 500; };
                    cells.push_back({hypotMm(dx, dz), {centre(x, v[k::originX]), centre(z, v[k::originZ])}});
                }
            std::stable_sort(cells.begin(), cells.end(), [](const auto& l, const auto& r) { return l.first < r.first; });
            size_t slot = kResident;
            for (const auto& [d, p] : cells) {
                if (slot >= kResident + kShoal) break;
                bool near = false;
                for (size_t j = kResident; j < slot; ++j) near = near || hypotMm(xs[j] - p.first, zs[j] - p.second) < 2500;
                if (near) continue;
                xs[slot] = p.first; zs[slot] = p.second; fr[slot] = freezePointMilli(-bankMm(p.first, p.second), 0);
                amount[slot] = 1; depleted[slot] = -1; ++slot;
            }
            v["shoal"] = 1;
        } else if (!run && v["shoal"]) {
            for (size_t i = kResident; i < xs.size(); ++i) amount[i] = 0;
            v["shoal"] = 0;
        }

        // Ecology resource step: harvests of this tick, then regrowth after the cooldown (shoal fish do not regrow).
        mech::EcologyResourceState nodes;
        for (size_t i = 0; i < xs.size(); ++i) {
            auto n = fishNode(i64(i) + 1, c.rate);
            if (i >= kResident) n.regrowPerPeriod = 0;
            n.amount = amount[i]; n.depletedAt = depleted[i];
            mech::ecologyAddResource(nodes, n);
        }
        nodes.lastTick = v[k::fishTick]; nodes.initialized = v[k::fishTick] > 0;
        mech::EcologyResourceInput input;

        const i64 hx = v[k::headX], hz = v[k::headZ];
        const i64 surge = v["surge"];
        const bool canFish = playing(c) && !sleeping(c) && c.moving && v[k::mealUntil] <= c.tick && v[k::job] == 0
                             && !taiga::bus::flag(c.game, c.sim, taiga::bus::kHunting)
                             && (v[k::food] <= kFullMilli || v[k::fish] == 0 || taiga::bus::flag(c.game, c.sim, taiga::bus::kSharing))
                             && (bankMm(c.x, c.z) <= 940 || v["flooded"]);
        const i64 second = c.tick / c.rate;
        // Stage 3's hunt (wildlife.js catchAt/advanceHunt for fish) catches them when taiga_wildlife is loaded:
        // it holds one (taiga_fish_hunt), bites at .48 s (taiga_fish_caught, counted here), and on release
        // after a bite the salmon hides and starts its cooldown. Without it the simplified catch below runs.
        const bool shared = loaded(c.game, "taiga_wildlife");
        const i64 held = shared ? taiga::bus::get(c.game, c.sim, taiga::bus::kFishHunt).floorInt() : 0;
        if (const i64 bit = shared ? taiga::bus::take(c.game, c.sim, taiga::bus::kFishCaught).floorInt() : 0; bit > 0) {
            v[k::fish] += 1;
            v["fishBitten"] = bit;
        }
        int released = -1;
        if (v["fishHeld"] > 0 && held != v["fishHeld"]) {
            if (v["fishBitten"] == v["fishHeld"])
                for (size_t i = 0; i < ent.size(); ++i)
                    if (ent[i] + 1 == v["fishHeld"]) { released = int(i); input.harvests.push_back({i64(i) + 1, 1, 1}); }
            v["fishBitten"] = 0;
        }
        v["fishHeld"] = held;
        int caught = -1;
        i64 nearest = 31000, nearX = 0, nearZ = 0;
        for (size_t i = 0; i < xs.size(); ++i) {
            Entity e = Entity::fromPacked(uint64_t(ent[i]));
            const bool alive = e != kNullEntity && c.sim.world().alive(e);
            if (alive && held > 0 && ent[i] + 1 == held) continue;   // in the bear's jaws: stage 3 moves it
            i64 px = xs[i], pz = zs[i];   // wildlife.js: hidden beyond 31 m of the bear
            if (alive) if (const auto* t = c.sim.world().tryGet<Transform>(e)) { px = mm(t->pos.x) + v[k::originX]; pz = mm(t->pos.z) + v[k::originZ]; }
            const i64 iceHere = iceMilli(cl.ice, bankMm(xs[i], zs[i]), fr[i]);
            const bool visible = amount[i] > 0 && i != size_t(released) && fishVisible(iceHere)
                                 && groundMm(c, xs[i], zs[i]) < kWaterLevelMm + surge - 180 && hypotMm(px - c.x, pz - c.z) < 31000;
            if (visible && !alive && type >= 0) {
                Vec3 p; p.x = metres(xs[i] - v[k::originX]); p.z = metres(zs[i] - v[k::originZ]);
                p.y = c.game.groundHeight(c.sim, p);
                e = c.game.spawn(c.sim, uint16_t(type), 0, p);
                ent[i] = int64_t(e.packed());
            } else if (!visible && alive) {
                if (auto* u = c.sim.world().tryGet<Unit>(e)) u->hp = Real{};
                ent[i] = int64_t(kNullEntity.packed());
            }
            if (!visible || e == kNullEntity || !c.sim.world().alive(e)) continue;
            const auto* t = c.sim.world().tryGet<Transform>(e);
            if (!t) continue;
            const i64 fishX = mm(t->pos.x) + v[k::originX], fishZ = mm(t->pos.z) + v[k::originZ];
            if ((c.tick + i64(i)) % c.rate == 0) {
                const auto [wx, wz] = waypoint(c, i, xs[i], zs[i], fishZ, second);
                Vec3 q; q.x = metres(wx - v[k::originX]); q.z = metres(wz - v[k::originZ]);
                c.game.orderUnits(c.sim, {e}, kCmdMove, q);
            }
            const i64 d = hypotMm(fishX - c.x, fishZ - c.z);
            if (d < nearest) { nearest = d; nearX = fishX; nearZ = fishZ; }
            if (caught >= 0 || !canFish || shared) continue;
            if (!inSwipe(c.x, c.z, hx, hz, fishX, fishZ, skill(c, taiga::bus::kSkillHunting))) continue;
            const i64 midX = (c.x * 3 + fishX * 7) / 10, midZ = (c.z * 3 + fishZ * 7) / 10;
            if (iceMilli(cl.ice, bankMm(midX, midZ), freezePointMilli(-bankMm(midX, midZ), 0)) > 240) continue;
            caught = int(i);
            input.harvests.push_back({i64(i) + 1, 1, 1});
        }
        v["fishNear"] = nearest < 31000;
        v["fishNearX"] = nearX; v["fishNearZ"] = nearZ;
        if (mech::stepEcologyResources(nodes, c.tick, input)) {
            v[k::fishTick] = c.tick;
            for (size_t i = 0; i < xs.size(); ++i) {
                const auto& n = nodes.nodes.at(i64(i) + 1);
                amount[i] = n.amount; depleted[i] = n.depletedAt;
            }
        }
        if (caught >= 0 && amount[size_t(caught)] == 0) {
            Entity e = Entity::fromPacked(uint64_t(ent[size_t(caught)]));
            if (auto* u = c.sim.world().tryGet<Unit>(e)) u->hp = Real{};
            ent[size_t(caught)] = int64_t(kNullEntity.packed());
            const i64 before = v[k::food];
            eat(c, run ? kSalmonRunFood : kFishFood);
            v[k::fish] += 1;
            v[k::mealUntil] = c.tick + seconds(kMealS10, c.rate);
            tell(c, "Лосось   +" + std::to_string((v[k::food] - before + 500) / 1000) + "% сытости", 2.5f);
            SimEvent ev; ev.type = kEvNative; ev.value = 1; ev.player = 1; ev.a = c.bear;   // presentation: the bear caught a salmon
            ev.pos.x = metres(c.x - v[k::originX]); ev.pos.z = metres(c.z - v[k::originZ]);
            c.sim.emit(ev);
        }
    }

    // ---- losing: starvation or a winter without a den ends the bear
    static void lose(Ctx& c) {
        auto& v = c.state.values;
        if (!v[k::lost] || v["lostTold"]) return;
        v["lostTold"] = 1;
        tell(c, v[k::lost] == 1 ? "Медведь не пережил голод" : "Зима пришла без укрытия", 8.f);
        if (auto* u = c.sim.world().tryGet<Unit>(c.bear)) u->hp = Real{};
    }

    static void publish(Ctx& c) {
        auto& v = c.state.values;
        namespace bus = taiga::bus;
        auto set = [&](const char* name, i64 value) { c.game.setVar(c.sim, name, Real::fromInt(value)); };
        auto setMilli = [&](const char* name, i64 milli) { c.game.setVar(c.sim, name, ratio(milli, 1000)); };
        const auto ys = yearState(c.state);
        const auto s = settings(c);
        setMilli(bus::kFood, v[k::food]);
        set(bus::kSeason, v[k::season]);
        set(bus::kYear, v[k::years]);
        set(bus::kSleeping, sleeping(c));
        set(bus::kWinter, v[k::season] == kWinter);
        set(bus::kFish, v[k::fish]);
        set(bus::kFishFood, bus::get(c.game, c.sim, bus::kIncident).floorInt() == bus::kIncidentSalmon ? kSalmonRunFood / 1000 : kFishFood / 1000);
        set(bus::kFishNear, v["fishNear"]);
        setMilli(bus::kFishNearX, v["fishNearX"] - v[k::originX]); setMilli(bus::kFishNearZ, v["fishNearZ"] - v[k::originZ]);
        setMilli(bus::kSurge, v["surge"]);
        set(bus::kFlooded, v["flooded"]);
        set(bus::kStarted, v[k::started]);
        set(bus::kLost, v[k::lost]);
        setMilli(bus::kFoodOverflow, v[k::overflow]);
        c.game.setVar(c.sim, bus::kMeal, ratio(std::max<i64>(0, v[k::mealUntil] - c.tick), c.rate));
        const bool atDen = v[k::home] && hypotMm(v[k::workX] - c.x, v[k::workZ] - c.z) <= 2000;
        set(bus::kShelter, atDen);
        set(bus::kDen, v[k::placed]);
        set(bus::kDenReady, v[k::home]);
        if (v[k::placed]) {
            setMilli(bus::kDenX, v[k::siteX] - v[k::originX]); setMilli(bus::kDenZ, v[k::siteZ] - v[k::originZ]);
            const double turns = unmicro(v["siteYaw"]) / (2 * dp::kPi);
            setMilli(bus::kDenYaw, i64(std::llround((turns - std::floor(turns)) * 1000)));
        }
        // HUD
        set(hud::foodPct, (v[k::food] + 999) / 1000);
        set(hud::lowFood, v[k::food] < 24000);
        const i64 left = remainingSeconds(ys, s);
        set(hud::minutes, left / 60); set(hud::tens, left % 60 / 10); set(hud::ones, left % 10);
        set(hud::urgent, left <= 60 && !v[k::home] && v[k::season] == kAutumn);
        const DenStage stage = DenStage(v[k::stage]);
        set(hud::denStage, v[k::placed] ? i64(stage) : 0);
        set(hud::denJob, v[k::job]);
        set(hud::denDist, v[k::placed] ? (distanceTo(c, target(c.state)) + 500) / 1000 : 0);
        const i64 pct = stage == DenStage::Dig ? v[k::dig] : stage == DenStage::Gather ? v[k::collection] : v[k::lining];
        set(hud::denPct, pct / 10000);
        const Climate cl = climate(ys, s);
        setMilli(bus::kCold, cl.ice); setMilli(bus::kSnow, cl.snowpack); setMilli(bus::kSnowfall, cl.snow);
        // the den hooks of stage 4's family helpers (village.js camp.activity(), seasons.js progress)
        const bool working = v[k::job] && v["jobArrived"] && (stage == DenStage::Dig || stage == DenStage::Line);
        set(bus::kDenActivity, working ? (stage == DenStage::Dig ? 1 : 2) : 0);
        setMilli(bus::kDenProgress, (stage == DenStage::Dig ? v[k::dig] : stage == DenStage::Line ? v[k::lining] : 0) / 1000);
        if (auto* rt = taiga::runtime(c.sim); rt) rt->world.setFrost(double(cl.ice) / 1000.0, double(cl.snowpack) / 1000.0);
        // Snow and ice are PHYSIS state (map physis.snowIce "external": this module is their one writer); the
        // flood surge is the NEREID map water rise. The terrain cover and the water draw from them.
        if (physis::externalSnowIce(c.sim.world())) {
            if (cl.snowpack != v["physisSnow"] || cl.ice != v["physisIce"]) {   // milli, written on change
                physis::writeSnowIce(c.sim.world(), ratio(cl.snowpack, 1000), ratio(cl.ice, 1000));
                v["physisSnow"] = cl.snowpack; v["physisIce"] = cl.ice;
            }
        }
        lib::nereid::setMapWaterRise(c.sim.world(), ratio(v["surge"], 1000));
        shareDen(c);
    }
    // The den in stage 1's world (collision, the earthwork the bear walks on): world.setDen as in den.js, only on change.
    static void shareDen(Ctx& c) {
        auto& v = c.state.values;
        auto* rt = taiga::runtime(c.sim);
        if (!rt) return;
        const i64 key = v[k::placed] ? 1 + v[k::dig] / 10000 : 0;   // 1 % steps of the dig
        if (rt->world.den() && key == v["sharedDen"]) return;
        if (!key) { if (rt->world.den()) rt->world.setDen(nullptr); v["sharedDen"] = 0; return; }
        taiga::geo::DenSite site;
        site.x = double(v[k::siteX]) / 1000.0; site.z = double(v[k::siteZ]) / 1000.0;
        site.y = double(groundMm(c, v[k::siteX], v[k::siteZ])) / 1000.0;
        site.workX = double(v[k::workX]) / 1000.0; site.workZ = double(v[k::workZ]) / 1000.0;
        const double yaw = unmicro(v["siteYaw"]);
        site.dx = std::cos(yaw); site.dz = -std::sin(yaw);
        site.progress = double(v[k::dig]) / 1000000.0;
        rt->world.setDen(&site);
        v["sharedDen"] = key;
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaSurvival() { return std::make_unique<TaigaSurvival>(); }
