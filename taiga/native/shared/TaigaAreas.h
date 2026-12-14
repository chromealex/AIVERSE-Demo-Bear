// Local hunting pressure of the original docs/journeys.js (atlas.areas): every catch loads the area around the bear
// (fish and game apart), the load decays over 70 s per unit and is cleared each winter. taiga_journeys owns the list
// and publishes it on the bus; other modules (taiga_wildlife: thinner herds, shoals) read it with pressure().
// Bus (map metres): taiga_areas = count, taiga_area<i>_x / _z, taiga_area<i>_load (load x 100, integer),
// taiga_area<i>_fish (0/1).
#pragma once
#include "TaigaMath.h"
#include <string>
#include <vector>

namespace taiga::areas {

using aiverse::Real;
using aiverse::operator""_fx;

struct Area { Real x{}, z{}; bool fish = false; Real load{}; };
inline constexpr size_t kMax = 32;

// journeys.js pressure(areas, pt, fish): the strongest load reaching pt (full within 27 m, fading out at 46 m).
inline Real pressure(const std::vector<Area>& areas, Real x, Real z, bool fish) {
    Real peak{};
    for (const auto& a : areas) {
        if (a.fish != fish) continue;
        const Real d = m::hypot(a.x - x, a.z - z);
        if (d < 46_fx) peak = m::max(peak, a.load * m::min(1_fx, (46_fx - d) / 19_fx));
    }
    return peak;
}
// journeys.js disturb(): load the area within 26 m (or open one; the weakest goes when there are 32).
inline Area& disturb(std::vector<Area>& areas, Real x, Real z, bool fish) {
    Area* hit = nullptr;
    for (auto& a : areas) if (a.fish == fish && m::hypot(a.x - x, a.z - z) < 26_fx) { hit = &a; break; }
    if (!hit) {
        if (areas.size() >= kMax) {
            size_t weakest = 0;
            for (size_t i = 1; i < areas.size(); ++i) if (areas[i].load < areas[weakest].load) weakest = i;
            areas.erase(areas.begin() + std::ptrdiff_t(weakest));
        }
        areas.push_back({x, z, fish, Real{}});
        hit = &areas.back();
    }
    hit->load = m::min(5_fx, hit->load + 1_fx);
    return *hit;
}
// Decay by dt / 70, dropping emptied areas (journeys.js step).
inline void decay(std::vector<Area>& areas, Real dt) {
    for (size_t i = areas.size(); i-- > 0;) {
        areas[i].load = areas[i].load - dt / 70_fx;
        if (areas[i].load <= Real{}) areas.erase(areas.begin() + std::ptrdiff_t(i));
    }
}

// Bus names of area i.
inline std::string var(size_t i, const char* field) { return "taiga_area" + std::to_string(i) + "_" + field; }

}  // namespace taiga::areas
