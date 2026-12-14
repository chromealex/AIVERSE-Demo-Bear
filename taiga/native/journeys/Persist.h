// NativeState layout of taiga_journeys: skills, completed expeditions, the trip and the quest log (the package's
// own Archive io, stored as bytes in an int64 array). Schema version: kSchema (save/Migrations.h).
#pragma once
#include "Expeditions.h"
#include "Skills.h"
#include "../shared/TaigaAreas.h"
#include "engine/core/Archive.h"
#include "engine/game/Native.h"
#include <cstring>
#include <string>

namespace taiga::trips {

inline constexpr int64_t kSchema = 1;

struct Journeys {
    skills::Progress skills;
    Atlas atlas;
    Real travelSeen{};      // not used by the sim: kept 0 (distance is measured per tick)
    int64_t fishSeen = 0, gameSeen = 0, marksSeen = 0;
    bool seen = false;      // counters above are initialised
    bool tracking = false;  // follow the scent (journeys.js track)
    std::vector<areas::Area> areas;   // hunting pressure (atlas.areas), world metres
    int64_t areasYear = 0;            // winters when the areas were last cleared (atlas.year)
    bool waypoint = false;            // the path to a hut is shown (journeys.js navigate)
    Real waypointX{}, waypointZ{};    // that hut's work spot, world metres
    int64_t bookPresses = 0;          // J presses: the view script opens / closes the field book on a change
    int64_t tripPresses = 0;          // X presses: the same for the book's expedition page
};

inline std::vector<int64_t> packBytes(const std::string& bytes) {
    std::vector<int64_t> out((bytes.size() + 7) / 8 + 1, 0);
    out[0] = int64_t(bytes.size());
    if (!bytes.empty()) std::memcpy(out.data() + 1, bytes.data(), bytes.size());
    return out;
}
inline std::string unpackBytes(const std::vector<int64_t>& v) {
    if (v.empty() || v[0] < 0 || size_t(v[0]) > (v.size() - 1) * 8) return {};
    std::string s(static_cast<size_t>(v[0]), '\0');
    if (!s.empty()) std::memcpy(s.data(), v.data() + 1, s.size());
    return s;
}

inline void write(const Journeys& j, aiverse::game::NativeState& st) {
    using aiverse::q16;
    auto& v = st.values;
    v["schema"] = kSchema;
    for (int s = 0; s < skills::kSkills; ++s) v[std::string("practice_") + skills::defs()[size_t(s)].id] = q16(j.skills.practice[size_t(s)]);
    for (int t = 0; t < kTrails; ++t) v[std::string("count_") + trails()[size_t(t)].id] = j.atlas.counts[size_t(t)];
    const Trip& t = j.atlas.trip;
    st.arrays["trip"] = {t.active, t.trail, q16(t.x), q16(t.z), q16(t.yaw), q16(t.originX), q16(t.originZ), t.side, t.placed, t.back,
                         q16(t.animalX), q16(t.animalZ), q16(t.animalYaw), q16(t.hold), t.n};
    auto& sites = st.arrays["sites"];
    sites.clear();
    for (const auto& s : j.atlas.sites) sites.insert(sites.end(), {s.trail, q16(s.x), q16(s.z)});
    auto& areaRows = st.arrays["areas"];
    areaRows.clear();
    for (const auto& a : j.areas) areaRows.insert(areaRows.end(), {q16(a.x), q16(a.z), a.fish, q16(a.load)});
    v["areasYear"] = j.areasYear; v["waypoint"] = j.waypoint; v["waypointX"] = q16(j.waypointX); v["waypointZ"] = q16(j.waypointZ);
    v["bookPresses"] = j.bookPresses;
    v["tripPresses"] = j.tripPresses;
    v["fishSeen"] = j.fishSeen; v["gameSeen"] = j.gameSeen; v["marksSeen"] = j.marksSeen; v["seen"] = j.seen; v["tracking"] = j.tracking;
    std::string bytes;
    aiverse::Archive ar(&bytes);
    auto log = j.atlas.log;
    aiverse::lib::mechanics::io(ar, log);
    st.arrays["quests"] = packBytes(bytes);
}

inline Journeys read(const aiverse::game::NativeState& st) {
    using aiverse::fromQ16;
    Journeys j;
    auto val = [&](const std::string& k, int64_t d) { const auto it = st.values.find(k); return it == st.values.end() ? d : it->second; };
    for (int s = 0; s < skills::kSkills; ++s) j.skills.practice[size_t(s)] = fromQ16(val(std::string("practice_") + skills::defs()[size_t(s)].id, 0));
    for (int t = 0; t < kTrails; ++t) j.atlas.counts[size_t(t)] = val(std::string("count_") + trails()[size_t(t)].id, 0);
    if (const auto it = st.arrays.find("trip"); it != st.arrays.end() && it->second.size() >= 15) {
        const auto& r = it->second;
        Trip& t = j.atlas.trip;
        t.active = r[0] != 0; t.trail = int(r[1]); t.x = fromQ16(r[2]); t.z = fromQ16(r[3]); t.yaw = fromQ16(r[4]);
        t.originX = fromQ16(r[5]); t.originZ = fromQ16(r[6]); t.side = int(r[7]); t.placed = r[8] != 0; t.back = r[9] != 0;
        t.animalX = fromQ16(r[10]); t.animalZ = fromQ16(r[11]); t.animalYaw = fromQ16(r[12]); t.hold = fromQ16(r[13]); t.n = r[14];
    }
    if (const auto it = st.arrays.find("sites"); it != st.arrays.end())
        for (size_t i = 0; i + 3 <= it->second.size(); i += 3)
            j.atlas.sites.push_back({int(it->second[i]), fromQ16(it->second[i + 1]), fromQ16(it->second[i + 2])});
    j.fishSeen = val("fishSeen", 0); j.gameSeen = val("gameSeen", 0); j.marksSeen = val("marksSeen", 0);
    j.seen = val("seen", 0) != 0; j.tracking = val("tracking", 0) != 0;
    if (const auto it = st.arrays.find("areas"); it != st.arrays.end())
        for (size_t i = 0; i + 4 <= it->second.size(); i += 4)
            j.areas.push_back({fromQ16(it->second[i]), fromQ16(it->second[i + 1]), it->second[i + 2] != 0, fromQ16(it->second[i + 3])});
    j.areasYear = val("areasYear", 0); j.waypoint = val("waypoint", 0) != 0;
    j.waypointX = fromQ16(val("waypointX", 0)); j.waypointZ = fromQ16(val("waypointZ", 0));
    j.bookPresses = val("bookPresses", 0);
    j.tripPresses = val("tripPresses", 0);
    if (const auto it = st.arrays.find("quests"); it != st.arrays.end()) {
        const std::string bytes = unpackBytes(it->second);
        if (!bytes.empty()) {
            aiverse::Archive ar(bytes);
            aiverse::lib::mechanics::QuestLog log;
            aiverse::lib::mechanics::io(ar, log);
            if (ar.ok() && aiverse::lib::mechanics::valid(log)) j.atlas.log = std::move(log);
        }
    }
    return j;
}

}  // namespace taiga::trips
