// steer::Ground over the Тайга map: heights from the GameCore heightfield, water from the map's '=' cells, trunks
// and rocks from the map entities. The trunk grid and the water bits are derived from the map once in setup and kept in
// the module's NativeState (no hidden instance state); queries read them back.
#pragma once
#include "Steer.h"
#include "engine/game/GameCore.h"
#include "engine/game/Native.h"
#include <map>
#include <string>

namespace taiga {

inline constexpr int kGroundCell = 4;   // metres per trunk-grid cell

// Trunk radii of the map entity types (docs/forest.js trunk widths; logs are low: animals step over them).
inline bool obstacleOf(const std::string& type, steer::Fixed& r, bool& low) {
    using steer::fx;
    static const std::map<std::string, std::pair<steer::Fixed, bool>> table = {
        {"pine_young", {fx(14, 100), false}}, {"pine", {fx(24, 100), false}}, {"pine_tall", {fx(36, 100), false}},
        {"birch", {fx(13, 100), false}}, {"rock", {fx(50, 100), false}}, {"boulder", {fx(125, 100), false}},
        {"log", {fx(26, 100), true}}};
    const auto it = table.find(type);
    if (it == table.end()) return false;
    r = it->second.first; low = it->second.second;
    return true;
}

// Fills state.arrays "gW" (water bits, 64 cells per value), "gS" (cell offsets) and "gO" (x, z, r, low per trunk).
inline void buildGround(const aiverse::Json& map, aiverse::game::NativeState& state) {
    const auto& size = map["size"];
    const int w = int(size.items().at(0).integer(0)), h = int(size.items().at(1).integer(0));
    state.values["gWidth"] = w; state.values["gHeight"] = h;
    std::vector<int64_t> wet(size_t((w * h + 63) / 64), 0);
    const auto& rows = map["terrain"]["rows"].items();
    for (int z = 0; z < h && z < int(rows.size()); ++z) {
        const std::string row = rows[size_t(z)].str();
        for (int x = 0; x < w && x < int(row.size()); ++x)
            if (row[size_t(x)] == '=') wet[size_t((z * w + x) / 64)] |= int64_t(1) << ((z * w + x) % 64);
    }
    const int cw = (w + kGroundCell - 1) / kGroundCell, ch = (h + kGroundCell - 1) / kGroundCell;
    std::vector<std::vector<int64_t>> cells(size_t(cw * ch));
    for (const auto& e : map["entities"].items()) {
        steer::Fixed r; bool low = false;
        if (!obstacleOf(e["type"].str(), r, low)) continue;
        const auto& pos = e["pos"].items();
        const steer::Fixed x = pos.at(0).fx(), z = pos.at(1).fx();
        const int cx = std::clamp(int(x.raw >> 16) / kGroundCell, 0, cw - 1), cz = std::clamp(int(z.raw >> 16) / kGroundCell, 0, ch - 1);
        auto& c = cells[size_t(cz * cw + cx)];
        c.insert(c.end(), {x.raw, z.raw, r.raw, low ? 1 : 0});
    }
    std::vector<int64_t> start{0}, flat;
    for (const auto& c : cells) { flat.insert(flat.end(), c.begin(), c.end()); start.push_back(int64_t(flat.size())); }
    state.arrays["gW"] = std::move(wet);
    state.arrays["gS"] = std::move(start);
    state.arrays["gO"] = std::move(flat);
}

class MapGround final : public steer::Ground {
public:
    MapGround(aiverse::game::GameCore& game, aiverse::Simulation& sim, const aiverse::game::NativeState& state)
        : game_(game), sim_(sim), wet_(state.arrays.at("gW")), start_(state.arrays.at("gS")), obs_(state.arrays.at("gO")),
          w_(int(state.values.at("gWidth"))), h_(int(state.values.at("gHeight"))) {}
    steer::Fixed height(steer::V2 p) const override { return game_.groundHeight(sim_, aiverse::Vec3{p.x, {}, p.y}); }
    bool wet(steer::V2 p) const override {
        const int x = int(p.x.raw >> 16), z = int(p.y.raw >> 16);
        if (x < 0 || z < 0 || x >= w_ || z >= h_) return true;   // off the map counts as impassable water
        const int i = z * w_ + x;
        return (wet_[size_t(i / 64)] >> (i % 64)) & 1;
    }
    void near(steer::V2 p, std::vector<steer::Circle>& out) const override {
        const int cw = (w_ + kGroundCell - 1) / kGroundCell, ch = (h_ + kGroundCell - 1) / kGroundCell;
        const int cx = int(p.x.raw >> 16) / kGroundCell, cz = int(p.y.raw >> 16) / kGroundCell;
        for (int z = std::max(0, cz - 1); z <= std::min(ch - 1, cz + 1); ++z)
            for (int x = std::max(0, cx - 1); x <= std::min(cw - 1, cx + 1); ++x) {
                const int c = z * cw + x;
                for (int64_t k = start_[size_t(c)]; k < start_[size_t(c + 1)]; k += 4)
                    out.push_back({{steer::Fixed::fromRaw(obs_[size_t(k)]), steer::Fixed::fromRaw(obs_[size_t(k + 1)])},
                                   steer::Fixed::fromRaw(obs_[size_t(k + 2)]), obs_[size_t(k + 3)] != 0});
            }
    }
    bool inside(steer::V2 p, steer::Fixed margin) const {
        return p.x > margin && p.y > margin && p.x < steer::Fixed::fromInt(w_) - margin && p.y < steer::Fixed::fromInt(h_) - margin;
    }

private:
    aiverse::game::GameCore& game_;
    aiverse::Simulation& sim_;
    const std::vector<int64_t>& wet_;
    const std::vector<int64_t>& start_;
    const std::vector<int64_t>& obs_;
    int w_, h_;
};

// Unit helpers shared by the stage 3 modules.
inline aiverse::Entity entityAt(const aiverse::game::NativeState& state, const std::string& key) {
    const auto it = state.values.find(key);
    return it == state.values.end() ? aiverse::kNullEntity : aiverse::Entity::fromPacked(uint64_t(it->second));
}
inline bool unitAlive(aiverse::Simulation& sim, aiverse::Entity e) {
    if (e == aiverse::kNullEntity || !sim.world().alive(e)) return false;
    const auto* u = sim.world().tryGet<aiverse::game::Unit>(e);
    return u && u->hp > aiverse::Real{};
}
// Silent removal (no death effects, no kill credit): the engine's own way to take a unit off the map.
inline void removeUnit(aiverse::Simulation& sim, aiverse::Entity e) {
    if (!unitAlive(sim, e)) return;
    auto& u = sim.world().get<aiverse::game::Unit>(e);
    u.hp = aiverse::Real{};
    u.flags |= aiverse::game::kUnitSilent;
}
// Place a unit kinematically (animals are not ordered around: the modules own their motion).
inline void placeUnit(aiverse::Simulation& sim, aiverse::Entity e, const steer::Body& b) {
    if (auto* t = sim.world().tryGet<aiverse::Transform>(e)) {
        t->prevPos = t->pos;
        t->pos = aiverse::Vec3{b.p.x, b.y, b.p.y};
        t->yaw = b.yaw;
    }
    if (auto* u = sim.world().tryGet<aiverse::game::Unit>(e)) u->facing = aiverse::Vec3{steer::sinTurns(b.yaw), {}, steer::cosTurns(b.yaw)};
}

}  // namespace taiga
