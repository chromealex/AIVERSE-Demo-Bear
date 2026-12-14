// taiga_survival: stage 2 of the AIVERSE port. The year (seasons, snow, river ice), satiety and its drain,
// hibernation, digging and lining the den, the salmon of the river and fishing them. Rules in SurvivalRules.h
// (world-calendar + survival-ecology), the shore in TaigaWater.h, the shared variables in TaigaBus.h.
//
// State: NativeState values / arrays only (rollback, saves and hashes come with them). Presentation: HUD overlays
// in rules.json read the trigger variables this module sets; messages go through GameCore::postMessage; the den
// mound and the salmon are ordinary rules types ("den", "salmon") spawned by this module.
#include "SurvivalRules.h"
#include "TaigaBus.h"
#include "TaigaWater.h"
#include "../core/TaigaWorld.h"
#include "engine/game/Components.h"
#include "engine/game/Script.h"
#include "engine/sim/CommonComponents.h"
#include <memory>
#include <stdexcept>

namespace {
using namespace aiverse;
using namespace aiverse::game;
using namespace taiga::survival;

// ---- conversions between engine Real (map cells = metres) and the rules' world millimetres
i64 mm(Real r) { return (r * Real::fromInt(1000)).floorInt(); }
Real metres(i64 v) { return Real::fromRatio(v, 1000); }
Real ratio(i64 v, i64 den) { return Real::fromRatio(v, den); }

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
constexpr const char* siteDir = "siteDir";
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
constexpr const char* snow = "taiga_snow";             // climate in milli
constexpr const char* ice = "taiga_ice";
constexpr const char* snowpack = "taiga_snowpack";
}  // namespace hud

int64_t& val(NativeState& s, const char* key) { return s.values[key]; }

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
            fr.push_back(freezePointMilli(-water.bankMm(x, z), grain));
        }
        state.arrays[k::fent].assign(xs.size(), int64_t(kNullEntity.packed()));
        state.arrays[k::famount].assign(xs.size(), 1);
        state.arrays[k::fdepleted].assign(xs.size(), -1);
        (void)sim;
    }

    bool scriptCommand(GameCore&, Simulation&, NativeState& state, const ScriptCommandDef& def, const Command&) const override {
        if (def.id != "den") return false;
        state.values[k::request] = 1;
        return true;
    }

    void tick(GameCore& game, Simulation& sim, NativeState& state) const override {
        auto& v = state.values;
        const i64 rate = sim.tickRate();
        const i64 tick = sim.tick();
        Entity bear = Entity::fromPacked(uint64_t(v.at(k::bear)));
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
        Ctx c{game, sim, state, bear, tick, rate, waterOf(game, v[k::originX], v[k::originZ])};
        c.x = mm(tr->pos.x) + v[k::originX];
        c.z = mm(tr->pos.z) + v[k::originZ];
        const i64 stepX = c.x - v[k::lastX], stepZ = c.z - v[k::lastZ];
        c.moving = hypotMm(stepX, stepZ) * rate > 250;   // > 0.25 m/s
        if (c.moving) { v[k::headX] = stepX; v[k::headZ] = stepZ; }
        v[k::lastX] = c.x; v[k::lastZ] = c.z;
        if (c.moving && !v[k::lost]) v[k::started] = 1;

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
        const taiga::TaigaWater& water;
        i64 x = 0, z = 0; bool moving = false;
    };
    static void tell(Ctx& c, const std::string& text, float seconds = 3.f) {
        c.game.postMessage(c.sim, 1, text, {}, seconds);
    }
    static bool sleeping(const Ctx& c) { return c.state.values.at(k::sleepTicks) > 0; }
    static bool playing(const Ctx& c) {
        const auto& v = c.state.values;
        return v.at(k::started) && !v.at(k::lost);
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
        const i64 drain = taiga::bus::flag(c.game, c.sim, taiga::bus::kResting) ? 500 : 1000;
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
        return {int(v.at(k::season)), v.at(k::seasonTicks), v.at(k::years), v.at(k::sleepTicks), v.at(k::home) != 0};
    }
    static YearSettings settings(const Ctx& c) { YearSettings s; s.tickRate = c.rate; return s; }

    static void year(Ctx& c) {
        auto& v = c.state.values;
        if (!playing(c)) return;
        if (v[k::sleepTicks] > 0) {
            if (--v[k::sleepTicks] == 0) {
                v[k::season] = kSpring; v[k::seasonTicks] = 0; v[k::years] += 1;
                const i64 cost = kSleepCost - mm(taiga::bus::get(c.game, c.sim, taiga::bus::kInsulation));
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
                        const i64 x = mm(t->pos.x) + v.at(k::originX), z = mm(t->pos.z) + v.at(k::originZ);
                        if (hypotMm(x - c.x, z - c.z) < 14000) out.push_back({x, z});
                    }
            };
            for (const char* t : {"pine_young", "pine", "pine_tall", "birch"}) collect(t, trees);
            for (const char* t : {"pine", "pine_tall"}) collect(t, mature);
            for (const char* t : {"rock", "boulder", "log", "den"}) collect(t, stones);
        }
        i64 heightMm(i64 x, i64 z) const override {
            const auto& v = c.state.values;
            Vec3 p; p.x = metres(x - v.at(k::originX)); p.z = metres(z - v.at(k::originZ));
            return mm(c.game.groundHeight(c.sim, p));
        }
        i64 bankMm(i64 x, i64 z) const override { return c.water.bankMm(x, z); }
        bool blocked(i64 x, i64 z, i64 r) const override {
            for (const auto* list : {&trees, &stones})
                for (auto [ox, oz] : *list) if (hypotMm(ox - x, oz - z) < r + 300) return true;
            return false;
        }
        bool roots(i64 x, i64 z, i64 r) const override {
            for (auto [ox, oz] : mature) if (hypotMm(ox - x, oz - z) < r) return true;
            return false;
        }
    };

    static std::pair<i64, i64> target(const NativeState& s) {
        const auto& v = s.values;
        return DenStage(v.at(k::stage)) == DenStage::Gather ? std::pair{v.at(k::grassX), v.at(k::grassZ)}
                                                             : std::pair{v.at(k::workX), v.at(k::workZ)};
    }
    static i64 reach(const NativeState& s) {
        switch (DenStage(s.values.at(k::stage))) {
            case DenStage::Gather: return kGrassReachMm;
            case DenStage::Home: return kHomeReachMm;
            default: return kDenReachMm;
        }
    }
    static i64 distanceTo(const Ctx& c, std::pair<i64, i64> p) { return hypotMm(p.first - c.x, p.second - c.z); }

    static void placeDen(Ctx& c, const DenSite& site) {
        auto& v = c.state.values;
        v[k::placed] = 1;
        v[k::siteX] = site.x; v[k::siteZ] = site.z; v[k::siteY] = site.y;
        v[k::workX] = site.workX; v[k::workZ] = site.workZ;
        v[k::grassX] = site.grassX; v[k::grassZ] = site.grassZ;
        v[k::siteDir] = site.dir; v[k::roots] = site.roots;
        v[k::stage] = int(DenStage::Dig);
        Vec3 p; p.x = metres(site.x - v[k::originX]); p.z = metres(site.z - v[k::originZ]);
        p.y = c.game.groundHeight(c.sim, p);
        const Entity mound = c.game.spawn(c.sim, uint16_t(c.game.rules().findType("den")), 0, p);
        v[k::denEntity] = int64_t(mound.packed());
        if (auto* u = c.sim.world().tryGet<Unit>(mound)) {
            // The entrance (+z of the model) faces back towards the work point.
            const Dir d = direction(site.dir);
            u->facing.x = ratio(-d.dx, 1000); u->facing.z = ratio(-d.dz, 1000); u->facing.y = Real{};
        }
    }

    static void den(Ctx& c) {
        auto& v = c.state.values;
        const bool request = v[k::request] != 0;
        v[k::request] = 0;
        if (v[k::lost]) { v[k::job] = 0; return; }
        const bool canSleep = v[k::season] == kWinter;
        const i64 required = kSleepCost - mm(taiga::bus::get(c.game, c.sim, taiga::bus::kInsulation)) + kSleepMargin;
        const DenStage stage = DenStage(v[k::stage]);
        const bool ready = !v[k::placed] || distanceTo(c, target(c.state)) <= reach(c.state);
        if (request) {
            if (v[k::job]) { v[k::job] = 0; tell(c, "Работа приостановлена", 1.8f); }
            else if (!sleeping(c)) {
                if (c.water.bankMm(c.x, c.z) < 200) tell(c, "Сначала выйдите на сухую землю");
                else if (v[k::mealUntil] > c.tick || taiga::bus::flag(c.game, c.sim, taiga::bus::kHunting)) tell(c, "Дождитесь окончания действия");
                else if (!ready)
                    tell(c, stage == DenStage::Gather ? "Подойдите к траве на 2 м" : v[k::home] ? "Подойдите к берлоге на 1,9 м"
                                                                                           : "Идите к входу. Копать можно с 6 м");
                else if (v[k::home]) {
                    if (!canSleep) tell(c, "Спать можно только зимой");
                    else if (v[k::food] < required) tell(c, "Для спячки нужно " + std::to_string((required + 999) / 1000) + "% сытости");
                    else {
                        v[k::sleepTicks] = seconds(31, c.rate);
                        c.game.addBuff(c.sim, c.bear, Stat::Speed, Real{}, Real{}, ratio(31, 10));
                        tell(c, "Медведь засыпает до весны");
                    }
                } else {
                    if (!v[k::placed]) {
                        const Terrain terrain(c);
                        const i64 hx = v[k::headX], hz = v[k::headZ];
                        int facing = 0;
                        if (hx || hz) facing = directionIndex(hx, hz);
                        else if (const auto* u = c.sim.world().tryGet<Unit>(c.bear)) facing = directionIndex(mm(u->facing.x), mm(u->facing.z));
                        if (const auto site = findDenSite(terrain, c.x, c.z, facing)) { placeDen(c, *site); v[k::started] = 1; }
                        else tell(c, "Поищите сухой склон или корни большого дерева", 4.f);
                    }
                    if (v[k::placed]) {
                        const auto [tx, tz] = target(c.state);
                        v[k::job] = 1; v[k::jobX] = tx; v[k::jobZ] = tz;
                        Vec3 p; p.x = metres(tx - v[k::originX]); p.z = metres(tz - v[k::originZ]);
                        c.game.orderUnits(c.sim, {c.bear}, kCmdMove, p);
                    }
                }
            }
        }
        if (v[k::job] == 1 && distanceTo(c, {v[k::jobX], v[k::jobZ]}) <= kArriveMm) {
            v[k::job] = 2; v[k::jobX] = c.x; v[k::jobZ] = c.z;
            c.game.orderUnits(c.sim, {c.bear}, kCmdStop, {});
        }
        if (v[k::job] == 2) {
            if (distanceTo(c, {v[k::jobX], v[k::jobZ]}) > kWanderMm) {
                v[k::job] = 0; tell(c, "Остановились. Нажмите ещё раз, чтобы продолжить", 2.f);
                return;
            }
            const i64 help = 0;   // cubs help from stage 3 can raise this (update.help)
            auto progress = [&](const char* key, i64 s10) {
                v[key] = std::min<i64>(1000000, v[key] + 1000000 * 10 * (1 + help) / (s10 * c.rate));
                return v[key] >= 1000000;
            };
            if (stage == DenStage::Dig && progress(k::dig, 72)) {
                v[k::stage] = int(DenStage::Gather); v[k::job] = 0;
                tell(c, "Нора выкопана. Соберите сухую траву", 4.f);
            } else if (stage == DenStage::Gather && progress(k::collection, 13)) {
                v[k::stage] = int(DenStage::Line); v[k::job] = 0;
                tell(c, "Отнесите траву ко входу в берлогу");
            } else if (stage == DenStage::Line && progress(k::lining, 36)) {
                v[k::stage] = int(DenStage::Home); v[k::home] = 1; v[k::job] = 0;
                tell(c, "Берлога готова");
            }
        }
    }

    // ---- salmon: one renewable node per fish, river ice hides them, the moving bear catches them
    static void salmon(Ctx& c) {
        auto& v = c.state.values;
        auto& a = c.state.arrays;
        auto& xs = a[k::fx]; auto& zs = a[k::fz]; auto& fr = a[k::ffreeze];
        auto& ent = a[k::fent]; auto& amount = a[k::famount]; auto& depleted = a[k::fdepleted];
        const int type = c.game.rules().findType("salmon");
        const Climate cl = climate(yearState(c.state), settings(c));
        const bool run = taiga::bus::get(c.game, c.sim, taiga::bus::kIncident).floorInt() == taiga::bus::kIncidentSalmon;

        // Ecology resource step: harvests of this tick, then regrowth after the cooldown.
        mech::EcologyResourceState nodes;
        for (size_t i = 0; i < xs.size(); ++i) {
            auto n = fishNode(i64(i) + 1, c.rate);
            n.amount = amount[i]; n.depletedAt = depleted[i];
            mech::ecologyAddResource(nodes, n);
        }
        nodes.lastTick = v[k::fishTick]; nodes.initialized = v[k::fishTick] > 0;
        mech::EcologyResourceInput input;

        const i64 hx = v[k::headX], hz = v[k::headZ];
        const bool canFish = playing(c) && !sleeping(c) && c.moving && v[k::mealUntil] <= c.tick && v[k::job] == 0
                             && !taiga::bus::flag(c.game, c.sim, taiga::bus::kHunting)
                             && (v[k::food] <= kFullMilli || v[k::fish] == 0)
                             && c.water.bankMm(c.x, c.z) <= 940;
        int caught = -1;
        for (size_t i = 0; i < xs.size(); ++i) {
            const i64 iceHere = iceMilli(cl.ice, c.water.bankMm(xs[i], zs[i]), fr[i]);
            const bool visible = amount[i] > 0 && fishVisible(iceHere);
            Entity e = Entity::fromPacked(uint64_t(ent[i]));
            const bool alive = e != kNullEntity && c.sim.world().alive(e);
            if (visible && !alive && type >= 0) {
                Vec3 p; p.x = metres(xs[i] - v[k::originX]); p.z = metres(zs[i] - v[k::originZ]);
                p.y = c.game.groundHeight(c.sim, p);
                e = c.game.spawn(c.sim, uint16_t(type), 0, p);
                ent[i] = int64_t(e.packed());
                // Swim back and forth along the river: patrol to the next deep cell along z.
                Vec3 q = p; q.z = p.z + Real::fromInt((i % 2) ? 3 : -3);
                if (c.water.bankMm(xs[i], zs[i] + ((i % 2) ? 3000 : -3000)) < -500) c.game.orderUnits(c.sim, {e}, kCmdPatrol, q);
            } else if (!visible && alive) {
                if (auto* u = c.sim.world().tryGet<Unit>(e)) u->hp = Real{};
                ent[i] = int64_t(kNullEntity.packed());
            }
            if (!visible || caught >= 0 || !canFish || !alive) continue;
            const auto* t = c.sim.world().tryGet<Transform>(e);
            if (!t) continue;
            const i64 fishX = mm(t->pos.x) + v[k::originX], fishZ = mm(t->pos.z) + v[k::originZ];
            if (!inSwipe(c.x, c.z, hx, hz, fishX, fishZ, skill(c, taiga::bus::kSkillHunting))) continue;
            const i64 midX = (c.x * 3 + fishX * 7) / 10, midZ = (c.z * 3 + fishZ * 7) / 10;
            if (iceMilli(cl.ice, c.water.bankMm(midX, midZ), freezePointMilli(-c.water.bankMm(midX, midZ), 0)) > 240) continue;
            caught = int(i);
            input.harvests.push_back({i64(i) + 1, 1, 1});
        }
        if (const auto report = mech::stepEcologyResources(nodes, c.tick, input)) {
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
        set(bus::kStarted, v[k::started]);
        set(bus::kLost, v[k::lost]);
        setMilli(bus::kFoodOverflow, v[k::overflow]);
        const bool atDen = v[k::home] && hypotMm(v[k::workX] - c.x, v[k::workZ] - c.z) <= 2000;
        set(bus::kShelter, atDen);
        set(bus::kDen, v[k::placed]);
        set(bus::kDenReady, v[k::home]);
        if (v[k::placed]) {
            setMilli(bus::kDenX, v[k::siteX] - v[k::originX]); setMilli(bus::kDenZ, v[k::siteZ] - v[k::originZ]);
            setMilli(bus::kDenYaw, v[k::siteDir] * 1000 / 32);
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
        set(hud::snow, cl.snow); set(hud::ice, cl.ice); set(hud::snowpack, cl.snowpack);
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaSurvival() { return std::make_unique<TaigaSurvival>(); }
