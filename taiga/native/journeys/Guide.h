// The guide line and arrow of the original docs/journeys.js guide(): the path to a hut (navigate), following the
// scent of the nearest prey (track; stage 3 publishes taiga_scent*), or the active expedition's route.
#pragma once
#include "Persist.h"
#include <string>
#include <vector>

namespace taiga::trips {

struct Hut { Real x{}, z{}, food{}; };   // a finished hut's work spot (world metres) and its food (satiety %)
struct Scent { bool present = false; Real x{}, z{}; int kind = 0; };  // 1 hare, 2 deer, 3 salmon
inline const char* scentName(int kind) { return kind == 1 ? "Заяц" : kind == 2 ? "Олень" : kind == 3 ? "Лосось" : ""; }

struct Guide {
    bool shown = false;
    std::string title, task;
    bool target = false;
    P at;
};

// Drop a waypoint whose hut is gone or reached (guide(): huts().includes(waypoint), gap < 3).
inline void checkWaypoint(Journeys& j, const std::vector<Hut>& huts, P me) {
    if (!j.waypoint) return;
    bool found = false;
    for (const auto& h : huts) if (m::hypot(h.x - j.waypointX, h.z - j.waypointZ) < m::k(.01)) found = true;
    if (!found || m::hypot(j.waypointX - me.x, j.waypointZ - me.z) < 3_fx) j.waypoint = false;
}

inline Guide guide(const Journeys& j, const BearState& b, bool alert, const Scent& scent, int scentLevel) {
    Guide g;
    if (alert) return g;
    const P me{b.x, b.z};
    if (j.waypoint) {
        g.shown = true; g.title = "Стоянка"; g.task = "К запасам"; g.target = true; g.at = {j.waypointX, j.waypointZ};
    } else if (j.tracking) {
        g.shown = true; g.title = "По следу";
        const areas::Area* area = nullptr;
        for (const auto& a : j.areas)
            if (!a.fish && a.load >= 2_fx && m::hypot(a.x - me.x, a.z - me.z) < 37_fx) { area = &a; break; }
        if (scent.present) {
            g.target = true; g.at = {scent.x, scent.z}; g.task = scentName(scent.kind);
        } else {
            g.task = "Ищите следы · радиус " + std::to_string(15 + 4 * scentLevel) + " м";
            if (area) {
                const Real t = m::atan2r(me.z - area->z, me.x - area->x);
                g.task = "Звери ушли";
                g.target = true; g.at = {area->x + m::cosr(t) * 56_fx, area->z + m::sinr(t) * 56_fx};
            }
        }
    } else if (j.atlas.trip.active) {
        const Route r = route(j.atlas, b);
        g.shown = true; g.title = trails()[size_t(j.atlas.trip.trail)].name; g.task = r.task; g.target = true; g.at = r.at;
    }
    return g;
}

// atlas.js showSkills(): «Дичи здесь …, рыбы …».
inline std::string localGame(const Journeys& j, P me) {
    auto health = [&](bool fish) {
        static const char* words[3] = {"много", "осталось немного", "мало"};
        const int64_t i = std::min<int64_t>(2, m::floor(areas::pressure(j.areas, me.x, me.z, fish) / m::k(1.65)));
        return words[size_t(std::max<int64_t>(0, i))];
    };
    return std::string("Дичи здесь ") + health(false) + ", рыбы " + health(true) +
           ". Частая охота отпугивает зверей. Смените место и дайте угодьям восстановиться.";
}

}  // namespace taiga::trips
