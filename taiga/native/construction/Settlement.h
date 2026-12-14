// The build queue of the original docs/building.js settlement(): stock, construction sites with staged
// deliveries, the active job (building or gathering), supply nodes, caches and the comfort bonuses of finished
// buildings. Pure state machine over plain data; the native module (TaigaConstruction.cpp) feeds it the bear and the
// facts of the other modules each tick and applies its outputs (messages, bus variables, structure units).
// Persistent fields live in NativeState (save/load, rollback); see read()/write().
#pragma once
#include "Building.h"
#include "engine/game/Native.h"
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace taiga::build {

enum class Job : int { None = 0, Build = 1, Gather = 2 };

// Worker tasks on the bus (agreed with taiga_family).
enum Task : int { kTaskNone = 0, kTaskPatrol = 1, kTaskBerries = 2, kTaskRest = 3, kTaskCarry = 4, kTaskDen = 5,
                  kTaskHelp = 6, kTaskBuild = 7, kTaskSeek = 8, kTaskGather = 9 };
enum Role : int { kRoleNone = 0, kRolePartner = 1, kRoleCub = 2, kRoleGrownCub = 3, kRoleMother = 4 };
inline constexpr int kWorkers = 3;
inline constexpr std::array<int, 4> kVillagePlan{kBed, kStore, kWall, kRoof};
inline constexpr std::array<int64_t, kResources> kLoad{2, 4, 4};
inline constexpr std::array<const char*, kResources> kCargo{"брёвна", "ветки", "траву"};
inline double villageDuration(int kind) {
    switch (kind) { case kHut: return 14; case kWall: return 6; case kRoof: return 9; case kBed: return 5; default: return 6; }
}

struct Worker {
    bool hasNode = false;
    Node node;
    int64_t nodeYear = 0;
    int haul = -1;                 // resource carried home, -1 none
    Real harvest{}, deadline{};
    int task = kTaskNone;
    Real tx{}, tz{}, fx{}, fz{};   // walk target, face target (world metres)
    bool face = false;
};
struct Camp {                      // village.js `v` (the settlement's village object)
    Real yaw{};
    Stock stock{0, 0, 0};
    int next = 0;                  // index in kVillagePlan of the next building to plan
    bool enabled = true;
    Real nextScan{}, nextPlot{};
    int64_t lastYear = -1;
    std::vector<Node> forest;
    std::array<Worker, kWorkers> crew;
};


struct Settlement {
    Stock stock{3, 5, 4};          // the original's starting stock
    std::vector<Lot> lots;
    std::vector<int64_t> used;     // supply cells gathered this year (cellId)
    int64_t year = 0;              // winters when `used` was last cleared
    int focus = -1;                // order the player is filling (index in lots), -1 none
    int seek = -1;                 // resource the player looks for (arrow), -1 none
    Job job = Job::None;
    int jobLot = -1;               // Build: lot index
    int64_t jobCell = 0;           // Gather: supply cell
    int jobKind = 0;               // Gather: resource
    Real jobElapsed{};
    Real overflowSeen{};           // last taiga_food_overflow seen (cumulative)
    bool village = false;          // a settlement exists (bus taiga_village)
    Real villageX{}, villageZ{};
    bool walking = false;          // Build: the bear still walks its approach path onto the work spot
    Path path;
    Real jobAngle{};               // Gather: heading to the node (the bear turns its nose to it)
    // Planning mode (construction.js): the panel, the chosen kind and the aimed site.
    bool plan = false;
    int planKind = 1;              // PlanId (Planning.h)
    Real aimX{}, aimZ{}, aimYaw{};
    Camp camp;                     // the family camp (village.js), when `village`
};

// ---- persistence (NativeState). Schema version of these keys: kSchema (save/Migrations.h upgrades older ones).
inline constexpr int64_t kSchema = 1;
inline constexpr size_t kLotStride = 14;
inline void write(const Settlement& s, aiverse::game::NativeState& st) {
    auto& v = st.values;
    v["schema"] = kSchema;
    for (int i = 0; i < kResources; ++i) v["stock" + std::to_string(i)] = s.stock[size_t(i)];
    v["year"] = s.year; v["focus"] = s.focus; v["seek"] = s.seek;
    v["job"] = int64_t(s.job); v["jobLot"] = s.jobLot; v["jobCell"] = s.jobCell; v["jobKind"] = s.jobKind;
    v["jobElapsed"] = aiverse::q16(s.jobElapsed); v["overflowSeen"] = aiverse::q16(s.overflowSeen);
    v["village"] = s.village; v["villageX"] = aiverse::q16(s.villageX); v["villageZ"] = aiverse::q16(s.villageZ);
    v["walking"] = s.walking; v["jobAngle"] = aiverse::q16(s.jobAngle);
    const Path& w = s.path;
    st.arrays["path"] = {aiverse::q16(w.x), aiverse::q16(w.z), aiverse::q16(w.endX), aiverse::q16(w.endZ), aiverse::q16(w.yaw),
                         aiverse::q16(w.angle), aiverse::q16(w.duration), aiverse::q16(w.elapsed)};
    v["plan"] = s.plan; v["planKind"] = s.planKind;
    v["aimX"] = aiverse::q16(s.aimX); v["aimZ"] = aiverse::q16(s.aimZ); v["aimYaw"] = aiverse::q16(s.aimYaw);
    auto& lots = st.arrays["lots"];
    lots.clear();
    for (const auto& a : s.lots) {
        const int64_t row[kLotStride] = {a.kind, aiverse::q16(a.x), aiverse::q16(a.z), aiverse::q16(a.y), aiverse::q16(a.yaw),
                                         aiverse::q16(a.progress), a.paid, a.delivered[0], a.delivered[1], a.delivered[2],
                                         aiverse::q16(a.workX), aiverse::q16(a.workZ), aiverse::q16(a.workYaw), aiverse::q16(a.food)};
        lots.insert(lots.end(), row, row + kLotStride);
    }
    st.arrays["used"] = s.used;
    auto& flags = st.arrays["lotFlags"];   // shared | blocked << 1 per lot (village.js)
    flags.clear();
    for (const auto& a : s.lots) flags.push_back(int64_t(a.shared) | int64_t(a.blocked) << 1);
    const Camp& c = s.camp;
    v["campYaw"] = aiverse::q16(c.yaw); v["campNext"] = c.next; v["campEnabled"] = c.enabled;
    v["campNextScan"] = aiverse::q16(c.nextScan); v["campNextPlot"] = aiverse::q16(c.nextPlot); v["campLastYear"] = c.lastYear;
    for (int i = 0; i < kResources; ++i) v["campStock" + std::to_string(i)] = c.stock[size_t(i)];
    auto& forest = st.arrays["campForest"];
    forest.clear();
    for (const auto& n : c.forest) forest.insert(forest.end(), {n.cx, n.cz, n.kind, aiverse::q16(n.x), aiverse::q16(n.z), aiverse::q16(n.yaw)});
    auto& crew = st.arrays["campCrew"];
    crew.clear();
    for (const auto& w : c.crew)
        crew.insert(crew.end(), {w.hasNode, w.node.cx, w.node.cz, w.node.kind, aiverse::q16(w.node.x), aiverse::q16(w.node.z), w.nodeYear,
                                 w.haul, aiverse::q16(w.harvest), aiverse::q16(w.deadline), w.task, aiverse::q16(w.tx), aiverse::q16(w.tz),
                                 aiverse::q16(w.fx), aiverse::q16(w.fz), w.face});
}
inline Settlement read(const aiverse::game::NativeState& st) {
    Settlement s;
    auto val = [&](const std::string& k, int64_t d) { const auto it = st.values.find(k); return it == st.values.end() ? d : it->second; };
    for (int i = 0; i < kResources; ++i) s.stock[size_t(i)] = val("stock" + std::to_string(i), s.stock[size_t(i)]);
    s.year = val("year", 0); s.focus = int(val("focus", -1)); s.seek = int(val("seek", -1));
    s.job = Job(val("job", 0)); s.jobLot = int(val("jobLot", -1)); s.jobCell = val("jobCell", 0); s.jobKind = int(val("jobKind", 0));
    s.jobElapsed = aiverse::fromQ16(val("jobElapsed", 0)); s.overflowSeen = aiverse::fromQ16(val("overflowSeen", 0));
    s.village = val("village", 0) != 0; s.villageX = aiverse::fromQ16(val("villageX", 0)); s.villageZ = aiverse::fromQ16(val("villageZ", 0));
    s.walking = val("walking", 0) != 0; s.jobAngle = aiverse::fromQ16(val("jobAngle", 0));
    if (const auto it = st.arrays.find("path"); it != st.arrays.end() && it->second.size() == 8) {
        const auto& r = it->second;
        s.path = {aiverse::fromQ16(r[0]), aiverse::fromQ16(r[1]), aiverse::fromQ16(r[2]), aiverse::fromQ16(r[3]),
                  aiverse::fromQ16(r[4]), aiverse::fromQ16(r[5]), aiverse::fromQ16(r[6]), aiverse::fromQ16(r[7])};
    }
    s.plan = val("plan", 0) != 0; s.planKind = int(val("planKind", 1));
    s.aimX = aiverse::fromQ16(val("aimX", 0)); s.aimZ = aiverse::fromQ16(val("aimZ", 0)); s.aimYaw = aiverse::fromQ16(val("aimYaw", 0));
    if (const auto it = st.arrays.find("lots"); it != st.arrays.end())
        for (size_t i = 0; i + kLotStride <= it->second.size(); i += kLotStride) {
            const int64_t* r = it->second.data() + i;
            Lot a;
            a.kind = int(r[0]); a.x = aiverse::fromQ16(r[1]); a.z = aiverse::fromQ16(r[2]); a.y = aiverse::fromQ16(r[3]); a.yaw = aiverse::fromQ16(r[4]);
            a.progress = aiverse::fromQ16(r[5]); a.paid = r[6] != 0; a.delivered = {r[7], r[8], r[9]};
            a.workX = aiverse::fromQ16(r[10]); a.workZ = aiverse::fromQ16(r[11]); a.workYaw = aiverse::fromQ16(r[12]); a.food = aiverse::fromQ16(r[13]);
            s.lots.push_back(a);
        }
    if (const auto it = st.arrays.find("used"); it != st.arrays.end()) s.used = it->second;
    if (const auto it = st.arrays.find("lotFlags"); it != st.arrays.end())
        for (size_t i = 0; i < it->second.size() && i < s.lots.size(); ++i) {
            s.lots[i].shared = (it->second[i] & 1) != 0; s.lots[i].blocked = (it->second[i] & 2) != 0;
        }
    Camp& c = s.camp;
    c.yaw = aiverse::fromQ16(val("campYaw", 0)); c.next = int(val("campNext", 0)); c.enabled = val("campEnabled", 1) != 0;
    c.nextScan = aiverse::fromQ16(val("campNextScan", 0)); c.nextPlot = aiverse::fromQ16(val("campNextPlot", 0)); c.lastYear = val("campLastYear", -1);
    for (int i = 0; i < kResources; ++i) c.stock[size_t(i)] = val("campStock" + std::to_string(i), 0);
    if (const auto it = st.arrays.find("campForest"); it != st.arrays.end())
        for (size_t i = 0; i + 6 <= it->second.size(); i += 6) {
            const int64_t* r = it->second.data() + i;
            c.forest.push_back({r[0], r[1], int(r[2]), aiverse::fromQ16(r[3]), aiverse::fromQ16(r[4]), aiverse::fromQ16(r[5])});
        }
    if (const auto it = st.arrays.find("campCrew"); it != st.arrays.end())
        for (size_t k = 0; k < c.crew.size() && (k + 1) * 16 <= it->second.size(); ++k) {
            const int64_t* r = it->second.data() + k * 16;
            Worker& w = c.crew[k];
            w.hasNode = r[0] != 0; w.node = {r[1], r[2], int(r[3]), aiverse::fromQ16(r[4]), aiverse::fromQ16(r[5]), {}}; w.nodeYear = r[6];
            w.haul = int(r[7]); w.harvest = aiverse::fromQ16(r[8]); w.deadline = aiverse::fromQ16(r[9]); w.task = int(r[10]);
            w.tx = aiverse::fromQ16(r[11]); w.tz = aiverse::fromQ16(r[12]); w.fx = aiverse::fromQ16(r[13]); w.fz = aiverse::fromQ16(r[14]); w.face = r[15] != 0;
        }
    return s;
}

// ---- one tick
struct Facts {                    // from the other stages' components (TaigaOthers.h) and the bear
    Bear bear;
    bool moving = false;          // the player steers the bear this tick
    Real food{};                  // taiga_food
    Real overflow{};              // taiga_food_overflow (cumulative)
    int64_t winters = 0;          // taiga_winters (stage 3) or taiga_year
    bool busy = false;            // sleeping, hunting, lost: no work
    int strength = 0;             // taiga_skill_strength
    Den den;
};
struct Outcome {
    std::vector<std::string> messages;  // short notes for the player (building.js tell)
    Real foodAdd{};                     // satiety eaten from a cache (bus mailbox taiga_food_add)
    int insulation = 0;                 // bus taiga_insulation
    bool resting = false, sheltered = false;
    bool structuresChanged = false;     // finished/removed buildings: rebuild the structure units
    bool sitesChanged = false;          // the queue changed: rebuild the site markers
    bool villageFounded = false;
    int scoops = 0;                     // building strokes this tick (strength practice, journeys.js train)
    std::optional<std::array<Real, 3>> pose;  // where the job puts the bear this tick: x, z (world metres), yaw (radians)
    std::string story;                  // a longer guidance line (s.story with its own duration)
    double storySeconds = 0;
};
struct Hud {                            // building.js out.message / out.action / out.target
    std::string message, action;
    bool target = false;
    P targetAt;
};

inline std::vector<int> orders(const Settlement& s) {
    std::vector<int> out;
    for (size_t i = 0; i < s.lots.size(); ++i) if (!s.lots[i].shared && s.lots[i].progress < 1_fx) out.push_back(int(i));
    return out;
}
// The order the bear works on next (building.js pending).
inline int pending(const Settlement& s, P bear) {
    if (s.job == Job::Build && s.jobLot >= 0) return s.jobLot;
    const auto q = orders(s);
    if (std::find(q.begin(), q.end(), s.focus) != q.end()) return s.focus;
    int best = -1;
    for (int i : q) if (best < 0 || m::range(work(s.lots[size_t(i)]), bear) < m::range(work(s.lots[size_t(best)]), bear)) best = i;
    return best;
}

// Place an order or take a building down (building.js commit). Returns the message or the refusal.
inline bool place(Settlement& s, const Check& c, Outcome& out, Real bearYaw = Real{}) {
    if (s.job != Job::None || !c.ok()) return false;
    s.lots.push_back(c.lot);
    s.seek = -1;
    out.messages.push_back("В очереди · " + std::to_string(orders(s).size()) + " · " + types()[size_t(c.lot.kind)].name);
    out.sitesChanged = true;
    if (!s.village && c.lot.kind != kHut) {  // village.js found(): the first site founds the camp
        s.village = true; s.villageX = c.lot.workX; s.villageZ = c.lot.workZ; out.villageFounded = true;
        s.camp = Camp{};
        s.camp.yaw = bearYaw;
        out.story = "Здесь будет семейный лагерь"; out.storySeconds = 4;
    }
    return true;
}
inline bool remove(Settlement& s, int index, Outcome& out) {
    if (s.job != Job::None || index < 0 || size_t(index) >= s.lots.size()) return false;
    const Lot a = s.lots[size_t(index)];
    if (a.shared) {  // building.js commit: a family site returns its materials to the camp's stock
        if (a.paid) for (int i = 0; i < kResources; ++i) s.camp.stock[size_t(i)] += types()[size_t(a.kind)].cost[size_t(i)];
        s.lots.erase(s.lots.begin() + index);
        if (s.focus == index) s.focus = -1; else if (s.focus > index) --s.focus;
        out.messages.push_back("Площадка освобождена");
        out.structuresChanged = a.progress >= 1_fx;
        out.sitesChanged = true;
        return true;
    }
    const Stock back = refundOf(a);
    for (int i = 0; i < kResources; ++i) s.stock[size_t(i)] += back[size_t(i)];
    s.lots.erase(s.lots.begin() + index);
    if (s.focus == index) s.focus = -1; else if (s.focus > index) --s.focus;
    out.messages.push_back(a.progress >= 1_fx ? std::string("Материалы возвращены") : std::string("Заказ отменён · ") + types()[size_t(a.kind)].name);
    out.structuresChanged = a.progress >= 1_fx;
    out.sitesChanged = true;
    return true;
}

// Bring materials to the order (building.js deliver): pay it in full and start, or leave what the stock has.
inline void deliver(Settlement& s, const SiteQuery& q, Bear bear, int index, Outcome& out) {
    Lot& a = s.lots[size_t(index)];
    const Stock need = remaining(a);
    if (bool(affordable(s.stock, need))) {
        // start(): the bear walks onto the entrance, then builds.
        const auto path = approach(q, s.lots, bear, work(a), a.workYaw);
        if (!path || m::range(work(a), {bear.x, bear.z}) > m::k(6.6)) { out.messages.push_back("Подойдите со стороны входа"); return; }
        for (int i = 0; i < kResources; ++i) s.stock[size_t(i)] -= need[size_t(i)];
        a.paid = true; a.delivered = {0, 0, 0};
        s.job = Job::Build; s.jobLot = index; s.jobElapsed = Real{};
        s.walking = true; s.path = *path;
        return;
    }
    int64_t count = 0;
    for (int i = 0; i < kResources; ++i) {
        const int64_t amount = std::min(need[size_t(i)], s.stock[size_t(i)]);
        s.stock[size_t(i)] -= amount; a.delivered[size_t(i)] += amount; count += amount;
    }
    s.focus = index;
    const Stock left = remaining(a);
    s.seek = int(std::find_if(left.begin(), left.end(), [](int64_t n) { return n > 0; }) - left.begin());
    out.messages.push_back(std::string(count ? "Часть материалов на месте. " : "") + "По стрелке · " + resourceNames()[size_t(s.seek)]);
}

// Comfort of finished buildings and cache filling (building.js benefits).
inline void benefits(Settlement& s, const Facts& f, Outcome& out) {
    const P me{f.bear.x, f.bear.z};
    bool wall = false, bed = false;
    for (const auto& a : s.lots) {
        if (a.progress < 1_fx) continue;
        const Real near = m::range(centre(a), me);
        if (((a.kind == kBed && near < m::k(1.2)) || (a.kind == kHut && m::range(work(a), me) < m::k(2.4))) && !f.moving) out.resting = true;
        if (a.kind == kRoof && near < 5_fx) out.sheltered = true;
        if (f.den.placed && m::range(centre(a), {f.den.x, f.den.z}) < 9_fx) {
            if (a.kind == kWall) wall = true;
            if (a.kind == kBed) bed = true;
        }
    }
    out.insulation = (wall ? 4 : 0) + (bed ? 3 : 0);
    const Real overflow = f.overflow - s.overflowSeen;
    s.overflowSeen = f.overflow;
    if (overflow > Real{}) {
        int best = -1;
        for (size_t i = 0; i < s.lots.size(); ++i) {
            const auto& a = s.lots[i];
            if ((a.kind != kStore && a.kind != kHut) || a.progress < 1_fx || m::range(centre(a), me) >= 35_fx || a.food >= 40_fx) continue;
            if (best < 0 || m::range(centre(a), me) < m::range(centre(s.lots[size_t(best)]), me)) best = int(i);
        }
        if (best >= 0) {
            Lot& a = s.lots[size_t(best)];
            a.food = a.food + m::min(overflow, 40_fx - a.food);
            out.messages.push_back(std::string(types()[size_t(a.kind)].name) + " · запас еды " + std::to_string(m::round(a.food)) + "%");
        }
    }
}

struct Input { bool labor = false; };  // the interact action (InputFlow "build_labor")

// building.js update(): advance the job, handle the interact action and describe the next step.
inline Hud step(Settlement& s, const SiteQuery& q, const Facts& f, const Input& in, Real dt, const std::vector<Node>& nodes, Outcome& out) {
    Hud hud;
    if (s.year != f.winters) { s.year = f.winters; s.used.clear(); }
    benefits(s, f, out);
    const P me{f.bear.x, f.bear.z};
    const int a = pending(s, me);
    const Node* nearest = nullptr;
    for (const auto& n : nodes)
        if ((s.seek < 0 || s.seek == n.kind) && (!nearest || m::range({n.x, n.z}, me) < m::range({nearest->x, nearest->z}, me))) nearest = &n;
    int store = -1;
    for (size_t i = 0; i < s.lots.size(); ++i) {
        const auto& o = s.lots[i];
        if ((o.kind != kStore && o.kind != kHut) || o.progress < 1_fx) continue;
        if (m::range(o.kind == kHut ? work(o) : centre(o), me) >= m::k(2.34)) continue;
        if (store < 0 || o.food > s.lots[size_t(store)].food) store = int(i);
    }
    const bool gather = nearest && m::range({nearest->x, nearest->z}, me) < m::k(2.55);
    const bool seeking = s.seek >= 0;
    const bool canWork = !seeking && a >= 0 && m::range(work(s.lots[size_t(a)]), me) < 3_fx;
    const bool canEat = !seeking && store >= 0 && s.lots[size_t(store)].food > Real{} && f.food < m::k(99.5);
    Stock need{};
    int missing = -1;
    if (a >= 0) {
        need = remaining(s.lots[size_t(a)]);
        for (int i = 0; i < kResources; ++i) if (s.stock[size_t(i)] < need[size_t(i)]) { missing = i; break; }
    }
    const bool ready = a >= 0 && missing < 0;
    if (seeking && nearest) { hud.target = true; hud.targetAt = {nearest->x, nearest->z}; }
    else if (!seeking && a >= 0) { hud.target = true; hud.targetAt = work(s.lots[size_t(a)]); }
    if (seeking) hud.message = resourceNames()[size_t(s.seek)];
    else if (a >= 0) {
        const auto& lot = s.lots[size_t(a)];
        hud.message = std::string(types()[size_t(lot.kind)].name) + " · " +
                      (lot.paid ? std::to_string(m::floor(lot.progress * 100_fx)) + "%"
                       : ready  ? std::string("всё есть")
                                : std::string(resourceNames()[size_t(missing)]) + " +" + std::to_string(need[size_t(missing)] - s.stock[size_t(missing)]));
    }
    if (s.job == Job::Gather) hud.message = std::string(resourceNames()[size_t(s.jobKind)]) + " · " + std::to_string(m::floor(100_fx * s.jobElapsed / m::k(1.3))) + "%";
    if (hud.target && s.job == Job::None) hud.message += " · " + std::to_string(m::round(m::range(hud.targetAt, me))) + " м";
    if (seeking && !nearest) hud.message += " · ищите на суше";
    bool partly = false;
    for (int i = 0; i < kResources; ++i) if (need[size_t(i)] && s.stock[size_t(i)]) partly = true;
    const std::string laborLabel = a < 0 ? "" : s.lots[size_t(a)].paid ? "Достроить" : ready ? "Построить" : partly ? "Доставить"
                                                : std::string("Искать · ") + resourceNames()[size_t(missing)];
    hud.action = s.job != Job::None ? "Прервать" : canWork ? laborLabel
               : canEat ? "Поесть · " + std::to_string(-m::floor(-s.lots[size_t(store)].food)) + "%"
               : gather ? std::string("Собрать · ") + resourceNames()[size_t(nearest->kind)]
               : seeking ? "Снять метку" : "";
    if (hud.message.empty() && store >= 0)
        hud.message = std::string(types()[size_t(s.lots[size_t(store)].kind)].name) + " · " + std::to_string(-m::floor(-s.lots[size_t(store)].food)) + "/40%";
    if (hud.message.empty() && out.resting) hud.message = "Отдых · расход сил −50%";
    if (hud.message.empty() && out.sheltered) hud.message = "Под навесом";

    if (s.job != Job::None && (f.moving || in.labor)) {
        s.job = Job::None; s.jobLot = -1; s.walking = false;
        out.messages.push_back("Работа приостановлена");
    } else if (in.labor && s.job == Job::None && !f.busy) {
        if (canWork) deliver(s, q, f.bear, a, out); else if (canEat) {
            Lot& c = s.lots[size_t(store)];
            const Real n = m::min(100_fx - f.food, c.food);
            c.food = c.food - n; out.foodAdd = out.foodAdd + n;
            out.messages.push_back(std::string(types()[size_t(c.kind)].name) + " · +" + std::to_string(m::round(n)) + "% сытости");
        } else if (gather) {
            s.job = Job::Gather; s.jobCell = cellId(nearest->cx, nearest->cz); s.jobKind = nearest->kind; s.jobElapsed = Real{};
            s.jobAngle = m::atan2r(me.z - nearest->z, nearest->x - me.x);
        } else if (s.seek >= 0) s.seek = -1;
    }
    if (s.job == Job::Gather) {
        s.jobElapsed = s.jobElapsed + dt;
        const Real t = m::min(1_fx, s.jobElapsed / m::k(1.3));
        const Real yaw = f.bear.yaw + gap(s.jobAngle, f.bear.yaw) * m::smooth(Real{}, m::k(.35), t);
        out.pose = std::array<Real, 3>{f.bear.x, f.bear.z, yaw};
        if (s.jobElapsed >= m::k(1.3)) {
            const int64_t n = kGatherYield[size_t(s.jobKind)];
            s.stock[size_t(s.jobKind)] += n; s.used.push_back(s.jobCell); s.seek = -1; s.job = Job::None;
            out.messages.push_back(std::string(resourceNames()[size_t(s.jobKind)]) + " · +" + std::to_string(n));
        }
    } else if (s.job == Job::Build && s.walking && s.path.elapsed < s.path.duration) {
        Path& w = s.path;
        w.elapsed = w.elapsed + dt;
        const Real t = m::smooth(Real{}, w.duration, w.elapsed);
        out.pose = std::array<Real, 3>{w.x + t * (w.endX - w.x), w.z + t * (w.endZ - w.z), w.yaw + w.angle * t};
    } else if (s.job == Job::Build && s.jobLot >= 0 && size_t(s.jobLot) < s.lots.size()) {
        s.walking = false;
        Lot& lot = s.lots[size_t(s.jobLot)];
        const Real before = lot.progress;
        const Real rate = (1_fx + m::k(.1) * m::num(f.strength)) / m::k(types()[size_t(lot.kind)].seconds);
        lot.progress = m::min(1_fx, lot.progress + dt * rate);
        out.scoops += int(m::floor(lot.progress * 8_fx) - m::floor(before * 8_fx));
        if (lot.progress >= 1_fx) {
            s.job = Job::None; s.jobLot = -1;
            out.messages.push_back(std::string(types()[size_t(lot.kind)].name) + " · готово");
            out.structuresChanged = out.sitesChanged = true;
        }
    }
    return hud;
}

}  // namespace taiga::build
