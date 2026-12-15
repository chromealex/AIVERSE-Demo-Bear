// The river, ponds and their shores as the simulation sees them: built once from the map's water cells ('=' rows
// of maps/taiga.json, which tools/aiverse/make_map.mjs bakes from tools/aiverse/reference/world.js), integer only. Shared by the Тайга
// modules for bank checks so every module agrees on the shore.
//
// Coordinates are original world millimetres (map cell (cx, cz) covers world metres [origin + cx, origin + cx + 1)).
// bankMm follows the sign of tools/aiverse/reference/world.js bankDistance: positive on land (distance to the nearest water), negative
// inside water (distance to the nearest dry ground). Distances are 3-4 chamfer, accurate to a few per cent.
#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace taiga {

class TaigaWater {
public:
    TaigaWater() = default;
    // rows: map terrain rows (z = row, x = column); waterChar marks water; originMm: world mm of cell (0, 0)'s corner.
    TaigaWater(const std::vector<std::string>& rows, int64_t originXMm, int64_t originZMm, char waterChar = '=')
        : ox_(originXMm), oz_(originZMm) {
        h_ = int(rows.size());
        w_ = h_ ? int(rows[0].size()) : 0;
        wet_.assign(size_t(w_) * size_t(h_), 0);
        for (int z = 0; z < h_; ++z)
            for (int x = 0; x < w_ && x < int(rows[size_t(z)].size()); ++x)
                wet_[idx(x, z)] = rows[size_t(z)][size_t(x)] == waterChar;
        // Distance (mm, centre to centre) to the nearest cell of the other kind, two-pass chamfer.
        const int64_t inf = std::numeric_limits<int32_t>::max();
        std::vector<int64_t> toWater(wet_.size(), inf), toLand(wet_.size(), inf);
        for (size_t i = 0; i < wet_.size(); ++i) (wet_[i] ? toWater : toLand)[i] = 0;
        chamfer(toWater);
        chamfer(toLand);
        bank_.resize(wet_.size());
        for (size_t i = 0; i < wet_.size(); ++i)
            bank_[i] = int32_t(wet_[i] ? -(std::min(toLand[i], inf) - kHalf) : std::min(toWater[i], inf) - kHalf);
    }

    bool empty() const { return wet_.empty(); }
    int width() const { return w_; }
    int height() const { return h_; }
    bool cellWet(int cx, int cz) const { return inside(cx, cz) && wet_[idx(cx, cz)]; }
    int64_t cellBankMm(int cx, int cz) const { return inside(cx, cz) ? bank_[idx(cx, cz)] : kFar; }
    // Cell under a world point (floor division), -1 outside.
    int cellX(int64_t xMm) const { return floorDiv(xMm - ox_, 1000); }
    int cellZ(int64_t zMm) const { return floorDiv(zMm - oz_, 1000); }
    int64_t centreXMm(int cx) const { return ox_ + int64_t(cx) * 1000 + kHalf; }
    int64_t centreZMm(int cz) const { return oz_ + int64_t(cz) * 1000 + kHalf; }

    bool wet(int64_t xMm, int64_t zMm) const { return cellWet(cellX(xMm), cellZ(zMm)); }
    // Signed shore distance at a world point (see the header comment); far outside the map: a large positive value.
    int64_t bankMm(int64_t xMm, int64_t zMm) const { return cellBankMm(cellX(xMm), cellZ(zMm)); }

    static constexpr int64_t kFar = 1000000;   // 1 km: "no water near"

private:
    static constexpr int64_t kHalf = 500;
    static int floorDiv(int64_t a, int64_t b) { return int(a >= 0 ? a / b : -((-a + b - 1) / b)); }
    bool inside(int x, int z) const { return x >= 0 && z >= 0 && x < w_ && z < h_; }
    size_t idx(int x, int z) const { return size_t(z) * size_t(w_) + size_t(x); }
    void chamfer(std::vector<int64_t>& d) const {
        auto relax = [&](int x, int z, int nx, int nz, int64_t cost) {
            if (inside(nx, nz)) d[idx(x, z)] = std::min(d[idx(x, z)], d[idx(nx, nz)] + cost);
        };
        for (int z = 0; z < h_; ++z)
            for (int x = 0; x < w_; ++x) {
                relax(x, z, x - 1, z, 1000); relax(x, z, x, z - 1, 1000);
                relax(x, z, x - 1, z - 1, 1414); relax(x, z, x + 1, z - 1, 1414);
            }
        for (int z = h_ - 1; z >= 0; --z)
            for (int x = w_ - 1; x >= 0; --x) {
                relax(x, z, x + 1, z, 1000); relax(x, z, x, z + 1, 1000);
                relax(x, z, x + 1, z + 1, 1414); relax(x, z, x - 1, z + 1, 1414);
            }
    }

    int64_t ox_ = 0, oz_ = 0;
    int w_ = 0, h_ = 0;
    std::vector<uint8_t> wet_;
    std::vector<int32_t> bank_;
};

}  // namespace taiga
