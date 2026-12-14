// taiga_construction (stage 4): the camp of the original docs/building.js and docs/construction.js. The player
// orders buildings with the rules commands build_<kind> (a point on the map), takes them down with build_remove and
// works with taiga_labor (the interact action): deliver materials, build, gather supplies, eat from a cache. The
// queue, stock and caches live in NativeState (Settlement.h); finished buildings, sites and supply nodes are
// GameCore units of the types in rules.json (rebuilt from the state, so rollback and loading only need the state).
// Bus (TaigaBus.h): reads taiga_food, taiga_food_overflow, taiga_winters, taiga_sleeping, taiga_hunting, taiga_lost,
// taiga_den*, taiga_skill_strength; writes taiga_insulation, taiga_resting, taiga_sheltered, taiga_village* (map metres),
// taiga_stock_*, taiga_build_*; sends cache meals to the mailbox taiga_food_add and strokes to taiga_scoops.
#include "Planning.h"
#include "Village.h"
#include "../shared/TaigaHero.h"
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
        auto arg = [&](const char* name, int64_t d) {
            const int i = scriptArgIndex(def, name);
            return i < 0 || size_t(i) >= cmd.args.size() ? d : cmd.args[size_t(i)];
        };
        if (def.id == "ui_mode") {   // the view's modal screens: 0 none, 1 the field book, 2 the camp overview
            taiga::bus::set(game, sim, "taiga_modal", Real::fromInt(int(arg("mode", 0))));
            return true;
        }
        if (def.id == "legacy_chunk" || def.id == "legacy_end") return legacy(game, sim, state, def, cmd);
        if (def.id == "village_toggle") {   // village.js toggle(): pause / resume the camp's work
            if (!s.village) return false;
            s.camp.enabled = !s.camp.enabled;
            apply(game, sim, state, frame, s, out);
            return true;
        }
        if (def.id.rfind("plan_", 0) == 0) {
            const b::Den d = den(game, sim);
            const auto q = query(game, sim, frame);
            const b::Bear me = s.plan ? pinned(state, *bear) : *bear;
            if (def.id == "plan_open") {
                if (s.plan) b::close(s);
                else if (const auto why = b::open(q, me, s, d, busy(game, sim)); !why.empty()) out.messages.push_back(why);
                else pin(state, *bear);
            } else if (!s.plan && def.id != "plan_seek" && def.id != "plan_finish") {
                return false;
            } else if (def.id == "plan_close") b::close(s);
            else if (def.id == "plan_kind") b::choose(q, me, s, d, int(arg("kind", 1)));
            else if (def.id == "plan_turn") b::rotate(s, arg("dir", 1) < 0 ? -1 : 1);
            else if (def.id == "plan_nudge") {   // construction.js key(): W S A D = forward, back, left, right 0.32 m
                const int d = int(arg("dir", 0));
                const Real u = d == 0 ? m::k(.32) : d == 1 ? -m::k(.32) : Real{}, w = d == 2 ? -m::k(.32) : d == 3 ? m::k(.32) : Real{};
                b::nudge(me, s, u, w);
            }
            else if (def.id == "plan_aim") {
                const int at = scriptArgIndex(def, "at");
                if (at < 0 || size_t(at + 1) >= cmd.args.size()) return false;
                const m::P p = frame.toWorld({fromQ16(cmd.args[size_t(at)]), Real{}, fromQ16(cmd.args[size_t(at + 1)])});
                b::aimAt(me, s, p.x, p.z);
            } else if (def.id == "plan_confirm") accepted = b::confirm(q, me, s, d, out);
            else if (def.id == "plan_finish") b::finish(s, int(arg("order", -1)), out);
            else if (def.id == "plan_seek") b::seekResource(s, int(arg("resource", -1)), out);
            apply(game, sim, state, frame, s, out);
            return def.id == "plan_confirm" ? accepted : true;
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
            else accepted = b::place(s, check, out, bear->yaw);
        }
        apply(game, sim, state, frame, s, out);
        return accepted;
    }

    void tick(GameCore& game, Simulation& sim, NativeState& state) const override {
        const auto frame = taiga::site::Frame::of(game);
        auto bear = bearPose(game, sim, frame);
        if (!bear) return;
        b::Settlement s = b::read(state);
        b::Outcome out;
        namespace bus = taiga::bus;
        for (int i = 0; i < 3; ++i) {
            const Real add = bus::take(game, sim, kStockAdd[i]);
            if (add > Real{}) s.stock[size_t(i)] += add.floorInt();
        }
        auto& v = state.values;
        const Entity hero = taiga::findBear(game, sim);
        const auto in = taiga::hero::stick(sim);
        // Moving: the player steers (building.js: |forward| + |turn| > .12 stops the job).
        const bool moving = in.moveMag > 0;
        // main.js keydown: the overview takes every key (V / M close it), the planning panel takes V and its own
        // keys, the open field book only J / X (taiga_journeys); the rest are the actions of the free bear.
        const int modal = taiga::bus::get(game, sim, "taiga_modal").floorInt();
        const bool laborKey = taiga::hero::key(game, sim, "labor"), vKey = taiga::hero::key(game, sim, "plan"),
                   mKey = taiga::hero::key(game, sim, "town");
        const bool labor = laborKey && modal == 0 && !s.plan;
        const bool planKey = vKey && modal == 0;
        // M: the family camp overview (construction.js enterTown / exitTown), toggled by the view script on a change
        if ((mKey && modal != 1 && !s.plan) || (vKey && modal == 2)) state.values["townPresses"] += 1;
        // B (taiga_key_build): before the den has a site it opens the plan (main.js: input.build && !calendar.site()),
        // inside the plan it closes it (construction.js key); otherwise it is taiga_survival's den action.
        bool bOpen = false, bClose = false;
        {
            static const std::string bVar = taiga::keyVar("build");
            if (bus::flag(game, sim, bVar.c_str()) && (s.plan || !den(game, sim).placed)) {
                game.setVar(sim, bVar, Real{});
                bClose = s.plan;
                bOpen = !s.plan && modal == 0;
            }
        }

        // The family camp (village.js step) runs every tick, the planning panel included.
        {
            b::VillageOut vo;
            const b::VillageFacts vf = villageFacts(game, sim, s);
            b::villageStep(s, s.camp, query(game, sim, frame), s.plan || s.job != b::Job::None ? pinned(state, *bear) : *bear,
                           den(game, sim), vf, sim.dt(), out, vo);
            namespace bus = taiga::bus;
            bus::set(game, sim, "taiga_den_help", vo.denHelp);
            for (int i = 0; i < b::kWorkers; ++i) {
                const auto& w = s.camp.crew[size_t(i)];
                const std::string p = "taiga_worker" + std::to_string(i) + "_";
                const Vec3 to = frame.toMap(w.tx, w.tz), face = frame.toMap(w.fx, w.fz);
                bus::set(game, sim, (p + "task").c_str(), m::num(w.task));
                bus::set(game, sim, (p + "x").c_str(), to.x);
                bus::set(game, sim, (p + "z").c_str(), to.z);
                bus::set(game, sim, (p + "face").c_str(), w.face ? 1_fx : Real{});
                bus::set(game, sim, (p + "face_x").c_str(), face.x);
                bus::set(game, sim, (p + "face_z").c_str(), face.z);
            }
            for (const auto& r : vo.reports) { out.story = r; out.storySeconds = 4; }
            if (vo.lotsChanged) out.sitesChanged = true;
        }

        // Planning (construction.js): the bear stands still.
        if (bClose) b::close(s);
        else if (bOpen && !s.plan) {
            if (const auto why = b::open(query(game, sim, frame), *bear, s, den(game, sim), busy(game, sim)); !why.empty()) out.messages.push_back(why);
            else pin(state, *bear);
        }
        if (planKey && !bClose && !bOpen) {
            if (s.plan) b::close(s);
            else if (const auto why = b::open(query(game, sim, frame), *bear, s, den(game, sim), busy(game, sim)); !why.empty()) out.messages.push_back(why);
            else pin(state, *bear);
        }
        if (s.plan) {
            if (busy(game, sim)) b::close(s);
        }
        if (s.plan) {
            // main.js does not update the bear while planning (taiga_core skips its step: taiga_planning).
            // Keys come from the view script (Q / E, Space / Enter, 1-7, WASD / arrows: plan_* commands); a
            // gamepad stick moves the aim in the bear's frame (topDown.stick "screen": up = forward).
            const b::Bear me = pinned(state, *bear);
            if (moving) {
                const Real a = aiverse::fromQ16(int64_t(in.moveAngle & 0xFFFF));
                const Real mag = Real::fromRatio(in.moveMag, aiverse::direct_control::kMagMax);
                const Real forward = -aiverse::fxCosTurns(a) * mag, turn = -aiverse::fxSinTurns(a) * mag;
                const Real step = m::k(2.4) * sim.dt();
                b::nudge(me, s, forward * step, -turn * step);
            }
            bus::set(game, sim, taiga::kVarPlanning, s.plan ? 1_fx : Real{});
            bus::set(game, sim, taiga::kVarBusy, Real{});
            apply(game, sim, state, frame, s, out);
            return;
        }
        // construction.js update(): building.update runs only while the den is not being dug (busy = !work && ...).
        if (bus::get(game, sim, "taiga_den_job") != Real{}) {
            bus::set(game, sim, taiga::kVarBusy, Real{});
            bus::set(game, sim, kBuildTarget, Real{});
            apply(game, sim, state, frame, s, out);
            return;
        }
        // A job holds the bear where the job put it (building.js: p.speed = p.turn = 0).
        const bool held = s.job != b::Job::None;
        if (held) *bear = pinned(state, *bear);

        b::Facts f = facts(game, sim, *bear, moving);
        b::Input input;
        input.labor = v["labor"] != 0 || labor;
        v["labor"] = 0;

        // Supply nodes around the bear: rebuilt when it enters another 7 m cell or a node is used up.
        const auto q = query(game, sim, frame);
        const int64_t cell = b::cellId(m::floor(bear->x / 7_fx), m::floor(bear->z / 7_fx));
        const auto nodes = b::supplies(q, {bear->x, bear->z}, s.used);
        const size_t usedBefore = s.used.size();
        const b::Hud hud = b::step(s, q, f, input, sim.dt(), nodes, out);
        if (cell != v["nodesCell"] || s.used.size() != usedBefore) { v["nodesCell"] = cell; v["nodesDirty"] = 1; }

        // The bear where the job puts it (approach path, turning to a node), or kept still while it works.
        if (out.pose) taiga::hero::place(game, sim, frame, hero, (*out.pose)[0], (*out.pose)[1], (*out.pose)[2], true);
        else if (held) taiga::hero::place(game, sim, frame, hero, bear->x, bear->z, bear->yaw, false);
        if (out.pose) pin(state, {(*out.pose)[0], (*out.pose)[1], (*out.pose)[2]});
        else if (!held || s.job == b::Job::None) pin(state, *bear);

        // Bus outputs. taiga_core reads busy / planning: main.js steps the controller with no input while a job
        // runs (build.update returned busy) and not at all while the planning panel is open.
        bus::set(game, sim, taiga::kVarBusy, s.job != b::Job::None ? 1_fx : Real{});
        // p.working = !!job (building.js), written on a change only: taiga_survival writes it for the den job
        if (const int64_t working = s.job != b::Job::None; working != v["working"]) {
            bus::set(game, sim, taiga::kVarWorking, Real::fromInt(int(working)));
            v["working"] = working;
        }
        bus::set(game, sim, taiga::kVarPlanning, s.plan ? 1_fx : Real{});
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
        const std::string line = hud.message + (hud.action.empty() ? "" : " · G · " + hud.action);
        uint64_t fnv = 1469598103934665603ull;  // FNV-1a: the same on every platform (the value is in the hashed state)
        for (const unsigned char c : line) fnv = (fnv ^ c) * 1099511628211ull;
        const int64_t hash = int64_t(fnv >> 1);
        if (hash != v["hintHash"] && !line.empty() && sim.tick() >= uint32_t(v["hintTick"]) + sim.tickRate() * 2) {
            v["hintHash"] = hash; v["hintTick"] = sim.tick();
            game.postMessage(sim, 1, line, {}, 3.f, "hint");
        }
        state.arrays["hudTarget"] = {hud.target, q16(hud.targetAt.x), q16(hud.targetAt.z)};
        apply(game, sim, state, frame, s, out);
    }

    // The HUD of construction.js (stock tray, hint and action, arrow, orders, planning panel) for the view script
    // scripts/view/camp.lua. Player 1 only: everything here is that player's own camp.
    Json viewSnapshot(GameCore& game, Simulation& sim, uint8_t viewer) const override {
        if (viewer != 1) return Json();
        const NativeState* st = own(game, sim);
        const auto frame = taiga::site::Frame::of(game);
        const auto pose = bearPose(game, sim, frame);
        if (!st || !pose) return Json();
        b::Settlement s = b::read(*st);
        const b::Bear me = (s.plan || s.job != b::Job::None) ? pinned(*st, *pose) : *pose;
        const b::Den d = den(game, sim);
        const auto q = query(game, sim, frame);
        auto num = [](Real v) { return Json::number(v); };
        auto mapPoint = [&](Real x, Real z) {
            const Vec3 p = frame.toMap(x, z);
            Json o = Json::object();
            o.set("x", num(p.x)); o.set("z", num(p.z));
            return o;
        };
        Json j = Json::object();
        // Stock and what the queue still needs (queue()).
        const auto queue = b::orders(s);
        b::Stock need{};
        for (int i : queue) { const auto r = b::remaining(s.lots[size_t(i)]); for (int k = 0; k < b::kResources; ++k) need[size_t(k)] += r[size_t(k)]; }
        Json stock = Json::array(), needs = Json::array(), names = Json::array();
        for (int k = 0; k < b::kResources; ++k) {
            stock.push(Json::number(s.stock[size_t(k)])); needs.push(Json::number(need[size_t(k)]));
            names.push(Json::string(b::resourceNames()[size_t(k)]));
        }
        j.set("stock", stock); j.set("need", needs); j.set("resources", names);
        Json orders = Json::array();
        for (size_t n = 0; n < queue.size() && n < 16; ++n) {
            const auto& a = s.lots[size_t(queue[n])];
            Json o = Json::object();
            o.set("index", Json::number(int64_t(queue[n])));
            o.set("text", Json::string(std::to_string(n + 1) + ". " + b::types()[size_t(a.kind)].name + " · " +
                (a.paid ? std::to_string(m::floor(a.progress * 100_fx)) + "%" : std::to_string(m::round(m::range(b::work(a), {me.x, me.z}))) + " м")));
            orders.push(o);
        }
        j.set("orders", orders);
        j.set("seek", Json::number(int64_t(s.seek)));
        j.set("buildMenu", Json::fromBool(d.placed));
        j.set("working", Json::fromBool(s.job != b::Job::None));
        j.set("legacyOpen", Json::fromBool(!st->values.count("legacyDone") && s.lots.empty() && !s.village));
        // Hint, action and arrow of this tick (update()): the same step on a copy, without input.
        {
            b::Settlement copy = s;
            b::Outcome scratch;
            b::Facts f = facts(game, sim, me, false);
            const auto nodes = b::supplies(q, {me.x, me.z}, copy.used);
            const b::Hud hud = b::step(copy, q, f, {}, Real{}, nodes, scratch);
            j.set("message", Json::string(hud.message));
            j.set("action", Json::string(hud.action));
            j.set("target", Json::fromBool(hud.target));
            if (hud.target) j.set("targetAt", mapPoint(hud.targetAt.x, hud.targetAt.z));
        }
        j.set("bear", mapPoint(me.x, me.z));
        j.set("village", Json::fromBool(s.village));
        // journal.js records: the settlement lines of the family page
        Json records = Json::array();
        if (!s.lots.empty()) {
            int built = 0; Real food{};
            for (const auto& a : s.lots) { if (a.progress >= 1_fx) ++built; food = food + a.food; }
            records.push(Json::string("Построено · " + std::to_string(built) + "   /   В тайниках · " + std::to_string(food.floorInt()) + "%"));
        }
        if (s.village)
            records.push(Json::string("Семейный запас · брёвна " + std::to_string(s.camp.stock[0]) + ", ветки " +
                                      std::to_string(s.camp.stock[1]) + ", трава " + std::to_string(s.camp.stock[2])));
        j.set("records", records);
        {
            const auto it = st->values.find("townPresses");
            j.set("townKey", Json::number(it == st->values.end() ? int64_t(0) : it->second));
        }
        if (s.village) {
            j.set("villageAt", mapPoint(s.villageX, s.villageZ));
            const b::VillageFacts vf = villageFacts(game, sim, s);
            j.set("villageTask", Json::string(b::describe(s, s.camp, vf)));
            // The camp overview (construction.js townView).
            Json town = Json::object();
            town.set("enabled", Json::fromBool(s.camp.enabled));
            town.set("pause", Json::string(s.camp.enabled ? "Остановить работы" : "Возобновить работы"));
            town.set("stats", Json::string(vf.following ? "Отпустите семью для работы в лагере"
                                          : vf.paired ? "Семья помогает со строительством" : "Здесь может помогать ваша семья"));
            std::string communal;
            for (int k = 0; k < b::kResources; ++k)
                communal += std::string(k ? "  ·  " : "") + b::resourceNames()[size_t(k)] + " " + std::to_string(s.camp.stock[size_t(k)]);
            town.set("communal", Json::string(communal));
            Json team = Json::array();
            static const char* names[b::kWorkers] = {"Пара", "Медвежонок", "Медвежонок"};
            for (int i = 0; i < b::kWorkers; ++i) {
                if (!vf.helpers[size_t(i)].duty) continue;
                Json row = Json::object();
                row.set("slot", Json::number(int64_t(i)));
                row.set("name", Json::string(vf.helpers[size_t(i)].role == b::kRoleMother ? "Мама" : names[i]));
                row.set("task", Json::string(b::taskText(s, s.camp.crew[size_t(i)])));
                team.push(row);
            }
            town.set("team", team);
            town.set("yaw", num(m::engineYawFromRadians(s.camp.yaw)));
            town.set("food", Json::number(taiga::bus::get(game, sim, taiga::bus::kFood)));
            town.set("alert", Json::fromBool(taiga::bus::flag(game, sim, taiga::bus::kAlert)));
            j.set("town", town);
        }
        // The planning panel (preview()).
        Json plan = Json::object();
        plan.set("open", Json::fromBool(s.plan));
        if (s.plan) {
            const b::Preview p = b::preview(q, me, s, d);
            plan.set("kind", Json::number(int64_t(s.planKind)));
            plan.set("info", Json::string(b::planInfo(s.planKind)));
            plan.set("reason", Json::string(p.reason));
            plan.set("bad", Json::fromBool(p.bad));
            plan.set("cost", Json::string(p.cost));
            plan.set("ok", Json::string(p.ok));
            plan.set("enabled", Json::fromBool(p.enabled));
            plan.set("turns", Json::fromBool(s.planKind != b::kPlanRemove));
            plan.set("denPlaced", Json::fromBool(d.placed));
            Json aim = mapPoint(s.aimX, s.aimZ);
            aim.set("yaw", num(m::engineYawFromRadians(s.aimYaw)));
            plan.set("aim", aim);
            if (p.ghostShown) {
                Json g = mapPoint(p.ghost.x, p.ghost.z);
                g.set("yaw", num(m::engineYawFromRadians(p.ghost.yaw)));
                g.set("y", num(q.ground(p.ghost.x, p.ghost.z)));
                g.set("depth", num(b::depth(p.ghost.kind)));
                g.set("width", num(b::width(p.ghost.kind)));
                g.set("remove", Json::fromBool(p.ghostRemove));
                if (!p.ghostRemove && p.enabled) g.set("work", mapPoint(p.ghost.workX, p.ghost.workZ));
                plan.set("ghost", g);
            }
            Json labels = Json::array();
            for (const char* n : b::kPlanNames) labels.push(Json::string(n));
            plan.set("names", labels);
        }
        j.set("plan", plan);
        return j;
    }

    // Desktop Debug hot reload keeps NativeState: bring an older schema up to this build's (save/Migrations.h).
    bool adoptState(GameCore&, Simulation&, NativeState& state) const override {
        return taiga::save::upgrade(state, b::kSchema, taiga::save::constructionSteps());
    }

private:
    static b::Facts facts(GameCore& game, Simulation& sim, const b::Bear& bear, bool moving) {
        namespace bus = taiga::bus;
        b::Facts f;
        f.bear = bear; f.moving = moving;
        f.food = bus::get(game, sim, bus::kFood);
        f.overflow = bus::get(game, sim, bus::kFoodOverflow);
        f.winters = bus::get(game, sim, bus::kWinters).floorInt();
        f.busy = busy(game, sim);
        f.strength = int(bus::get(game, sim, bus::kSkillStrength).floorInt());
        f.den = den(game, sim);
        return f;
    }
    // The three.js save (localStorage "taiga.dynasty.1", read by the web shell's taiga-legacy plugin) arrives through the
    // command stream: legacy_chunk {seq, w0..w15} carries 3 bytes per word, legacy_end {bytes, hash} checks and imports
    // it (save/Migrations.h importLegacy) into both stage 4 modules. Once per match, and only into an empty camp.
    static bool legacy(GameCore& game, Simulation& sim, NativeState& state, const ScriptCommandDef& def, const Command& cmd) {
        auto& v = state.values;
        if (v["legacyDone"]) return false;
        auto& words = state.arrays["legacy"];
        auto arg = [&](const std::string& name) {
            const int i = scriptArgIndex(def, name);
            return i < 0 || size_t(i) >= cmd.args.size() ? int64_t(-1) : cmd.args[size_t(i)];
        };
        if (def.id == "legacy_chunk") {
            if (arg("seq") != int64_t(words.size()) / 16 || words.size() > 16 * 4096) return false;
            for (int k = 0; k < 16; ++k) words.push_back(arg("w" + std::to_string(k)));
            return true;
        }
        const int64_t bytes = arg("bytes"), hash = arg("hash");
        std::string text;
        for (const int64_t w : words)
            for (int k = 2; k >= 0; --k) if (int64_t(text.size()) < bytes) text.push_back(char((w >> (8 * k)) & 0xff));
        words.clear();
        uint32_t fnv = 2166136261u;
        for (const unsigned char c : text) fnv = (fnv ^ c) * 16777619u;
        if (int64_t(text.size()) != bytes || int64_t(fnv & 0x7fffffff) != hash) {
            game.postMessage(sim, 1, "Старое сохранение повреждено", {}, 4.f);
            return false;
        }
        b::Settlement current = b::read(state);
        if (!current.lots.empty() || current.village) { v["legacyDone"] = 1; return false; }
        std::optional<taiga::save::Imported> imported;
        try { imported = taiga::save::importLegacy(Json::parse(text)); } catch (const std::exception&) { imported.reset(); }
        if (!imported) { game.postMessage(sim, 1, "Старое сохранение не удалось перенести", {}, 4.f); v["legacyDone"] = 1; return false; }
        auto lotUnits = state.arrays["lotUnits"], nodeUnits = state.arrays["nodeUnits"];
        state = imported->construction;
        state.arrays["lotUnits"] = lotUnits; state.arrays["nodeUnits"] = nodeUnits;
        state.values["legacyDone"] = 1;
        const auto ids = game.native().ids();
        if (auto* store = sim.world().resource<NativeStore>())
            for (size_t i = 0; i < ids.size() && i < store->modules.size(); ++i)
                if (ids[i] == "taiga_journeys") store->modules[i] = imported->journeys;
        b::Outcome out;
        out.story = "Род продолжается: постройки, походы и навыки перенесены из прежней версии";
        out.storySeconds = 5;
        apply(game, sim, state, taiga::site::Frame::of(game), b::read(state), out);
        return true;
    }
    static b::VillageFacts villageFacts(GameCore& game, Simulation& sim, const b::Settlement& s) {
        namespace bus = taiga::bus;
        const auto frame = taiga::site::Frame::of(game);
        b::VillageFacts f;
        f.clock = Real::fromRatio(int64_t(sim.tick()), int64_t(sim.tickRate()));
        f.started = bus::flag(game, sim, bus::kStarted);
        f.sleeping = bus::flag(game, sim, bus::kSleeping);
        f.lost = bus::flag(game, sim, bus::kLost);
        f.paired = bus::flag(game, sim, "taiga_paired");
        f.following = bus::flag(game, sim, "taiga_following");
        f.winters = bus::get(game, sim, bus::kWinters).floorInt();
        f.denActivity = int(bus::get(game, sim, "taiga_den_activity").floorInt());
        f.denProgress = bus::get(game, sim, "taiga_den_progress");
        for (int i = 0; i < b::kWorkers; ++i) {
            const std::string p = "taiga_worker" + std::to_string(i) + "_";
            auto& h = f.helpers[size_t(i)];
            const Real at = bus::get(game, sim, (p + "at").c_str());
            h.duty = at >= Real{} && bus::get(game, sim, (p + "role").c_str()) > Real{};
            h.arrived = at == 1_fx;
            const m::P pos = frame.toWorld({bus::get(game, sim, (p + "px").c_str()), Real{}, bus::get(game, sim, (p + "pz").c_str())});
            h.x = pos.x; h.z = pos.z;
            h.role = int(bus::get(game, sim, (p + "role").c_str()).floorInt());
        }
        (void)s;
        return f;
    }
    static const NativeState* own(GameCore& game, Simulation& sim) {
        const auto ids = game.native().ids();
        const auto* store = sim.world().resourceConst<NativeStore>();
        for (size_t i = 0; i < ids.size(); ++i)
            if (ids[i] == "taiga_construction") return store && i < store->modules.size() ? &store->modules[i] : nullptr;
        return nullptr;
    }
    static bool busy(GameCore& game, Simulation& sim) {
        namespace bus = taiga::bus;
        return bus::flag(game, sim, bus::kSleeping) || bus::flag(game, sim, bus::kHunting) || bus::flag(game, sim, bus::kLost);
    }
    // Where the module holds the bear (planning, a job): the pose of the last tick it placed it.
    static void pin(NativeState& state, const b::Bear& p) {
        state.values["pinX"] = q16(p.x); state.values["pinZ"] = q16(p.z); state.values["pinYaw"] = q16(p.yaw);
        state.values["pinned"] = 1;
    }
    static b::Bear pinned(const NativeState& state, const b::Bear& fallback) {
        const auto& v = state.values;
        if (!v.count("pinned")) return fallback;
        return {fromQ16(v.at("pinX")), fromQ16(v.at("pinZ")), fromQ16(v.at("pinYaw"))};
    }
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
        q.unbuilt = [&game, &sim, f](Real x, Real z) { return taiga::site::clearance(game, sim, f, x, z, 4_fx, taiga::site::Blocks::NoStructures); };
        q.unstumped = [&game, &sim, f](Real x, Real z) { return taiga::site::clearance(game, sim, f, x, z, 4_fx, taiga::site::Blocks::NoStumps); };
        return q;
    }

    // Write the state back, post the notes and keep the structure units in step with the lots.
    static void apply(GameCore& game, Simulation& sim, NativeState& state, const taiga::site::Frame& f, const b::Settlement& s, const b::Outcome& out) {
        b::write(s, state);
        for (const auto& msg : out.messages) game.postMessage(sim, 1, msg, {}, 3.3f);
        if (!out.story.empty()) game.postMessage(sim, 1, out.story, {}, float(out.storySeconds));
        for (int i = 0; i < 3; ++i) taiga::bus::set(game, sim, kStock[i], m::num(s.stock[size_t(i)]));
        taiga::bus::set(game, sim, kVillage, s.village ? 1_fx : Real{});
        // The village is published in map metres (the Transform frame), as its reader (taiga_family) asked.
        const Vec3 village = f.toMap(s.villageX, s.villageZ);
        taiga::bus::set(game, sim, kVillageX, village.x);
        taiga::bus::set(game, sim, kVillageZ, village.z);
        auto& v = state.values;
        if (out.structuresChanged || out.sitesChanged || v["unitsDirty"]) { rebuildLots(game, sim, state, f, s); v["unitsDirty"] = 0; }
        if (v["nodesDirty"]) { rebuildNodes(game, sim, state, f, s); v["nodesDirty"] = 0; }
        syncStructures(sim, s);
    }
    // building.js refresh: finished buildings except beds are obstacles of the shared world (the bear collides with
    // them, world.near reports them). The world is derived data of taiga_core: re-sent whenever it or the lots change.
    static void syncStructures(Simulation& sim, const b::Settlement& s) {
        auto* handle = sim.world().resource<taiga::RuntimeHandle>();
        if (!handle || !handle->rt) return;
        taiga::Runtime* rt = handle->rt.get();
        uint64_t sig = 1469598103934665603ull;
        auto mix = [&](int64_t v) { sig = (sig ^ uint64_t(v)) * 1099511628211ull; };
        for (const auto& a : s.lots)
            if (a.progress >= 1_fx && a.kind != b::kBed) { mix(a.kind); mix(a.x.raw); mix(a.z.raw); mix(a.y.raw); mix(a.yaw.raw); }
        // taiga_core rebuilds its Runtime after a load: a new world without structures (weak_ptr: no address reuse)
        static std::weak_ptr<taiga::Runtime> sentTo;
        static uint64_t sent = 0;
        if (sentTo.lock() == handle->rt && sent == sig) return;
        std::vector<taiga::geo::Block> list;
        for (const auto& a : s.lots) {
            if (a.progress < 1_fx || a.kind == b::kBed) continue;
            const auto& d = b::types()[size_t(a.kind)];
            taiga::geo::Block o;
            o.kind = taiga::geo::Kind::Structure;
            o.x = a.x.toDouble(); o.z = a.z.toDouble(); o.y = a.y.toDouble();
            o.r = d.depth; o.h = d.height; o.half = std::max(0.0, d.width - d.depth);
            o.dx = std::sin(a.yaw.toDouble()); o.dz = std::cos(a.yaw.toDouble());
            o.tag = a.kind;
            list.push_back(std::move(o));
        }
        rt->world.setStructures(std::move(list));
        sentTo = handle->rt; sent = sig;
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
