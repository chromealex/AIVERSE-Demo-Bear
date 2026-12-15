// C++ port of tools/aiverse/reference/world.js: see World.h. Line-by-line with the JS so both versions agree.
#include "World.h"
#include <algorithm>
#include <limits>

namespace taiga::geo {
using std::abs; using std::cos; using std::exp; using std::floor; using std::hypot; using std::max; using std::min;
using std::sin; using std::sqrt;
static constexpr double kInf = std::numeric_limits<double>::infinity();

uint32_t hash(int32_t i, int32_t j, int32_t s) {
    uint32_t h = (uint32_t(i) * 0x1f1f1f1fu) ^ (uint32_t(j) * 0x6593a3b5u) ^ uint32_t(s);
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return h ^ (h >> 16);
}
double noise(double x, double z, int32_t seed) {
    const double fi = floor(x), fj = floor(z);
    const int32_t i = int32_t(fi), j = int32_t(fj);
    const double a = smooth(0, 1, x - fi), b = smooth(0, 1, z - fj);
    return mix(mix(hash(i, j, seed), hash(i + 1, j, seed), a), mix(hash(i, j + 1, seed), hash(i + 1, j + 1, seed), a), b) / 2147483648.0 - 1;
}
double trail(double x) { return 2.9 * sin(.17 * x) - 1.4 * sin(.32 * x) + 1.2 * sin(x * .073); }
double riverX(double i, double z) { return 28 + 108 * i + 4.9 * sin(z * .087) + 2.5 * sin(z * .177) + 11 * noise(i * 3.1, z * .021, 8729); }
double riverIndex(double x, double z) { return jsRound((x - 28 - 4.9 * sin(z * .087) - 2.5 * sin(z * .177)) / 108); }
double channel(double x, double z) { return x - riverX(riverIndex(x, z), z); }
Pool pool(double i, double j) { const double z = j * 82 + 4, x = riverX(i, z) + 2.1; return {x, z, x + 5.88}; }
Pond pond(double i, double j) { return {68 + i * 108 + 5 * sin(j * 11), 26 + j * 82 + 4 * sin(5 * i)}; }
double bankDistance(double x, double z) {
    const double i = riverIndex(x, z);
    const double stream = abs(x - riverX(i, z)) - (3.14 + 1.09 * sin(z * .145 + x * .021) + .82 * noise(x * .09, z * .13, 177));
    const Pool basin = pool(i, jsRound((z - 4) / 82));
    const Pond lake = pond(jsRound((x - 68) / 108), jsRound((z - 26) / 82));
    const double b = hypot(x - basin.x, (z - basin.z) * .89) - 6.12;
    const double l = hypot(x - lake.x, .75 * (z - lake.z)) - 8.2 + 1.28 * noise(x * .17, z * .12, 3009);
    const double t = max(0.0, 1.8 - abs(stream - b));
    return min(l, min(stream, b) - t * t / 7.2);
}
double freezePoint(double x, double z, double d, double axis) {
    const double grain = .047 * noise(x * .91, z * .91, 399) + .018 * noise(x * 3.2, z * 3.2, 145);
    if (axis > 15) return .115 + .436 * smooth(0, 7.7, -d) + grain;
    const Pool f = pool(riverIndex(x, z), jsRound((z - 4) / 82));
    const double plunge = hypot(x - f.lip + 1.23, (z - f.z) * .59);
    const double fast = 1 - smooth(.05, 2.4, axis);
    const double threshold = .195 + .51 * smooth(.0, 4.35, -d) + .18 * fast + grain;
    return max(threshold, 1.22 * (1 - smooth(1.43, 4.68, plunge)) + grain);
}
double waterY(double x, double z, double t, double surge) {
    return kWater + surge + .009 * sin(x * 2.4 + z * 4.6 - t * 3.2) + .006 * sin(-4.6 * x + 2.2 * z - t * 2.7) + .004 * sin(7.5 * x + 6.8 * z - t * 4.3);
}
double meadow(double x, double z) {
    const double first = 1 - smooth(5, 13, hypot(x - 20, (z - 1) * .84));
    const double clearing = smooth(.04, .64, noise(x * .038, z * .038, 623) + .31 * noise(x * .11, z * .11, 351));
    return max({first, clearing * smooth(8, 21, hypot(x, z)), 1 - smooth(2, 9, bankDistance(x, z))});
}
double elevation(double x, double z) {
    const double off = abs(trail(x) - z), w = smooth(1, 8, off);
    const double hill = .83 * sin(.119 * x + .07 * z) + .61 * cos(.183 * z - .086 * x) - .32 * cos(.41 * x + .17 * z);
    const double ledges = w * (.46 + .76 * cos(.36 * z + .19 * x) + .51 * sin(.23 * x - .27 * z));
    const double ground = .082 * sin(1.64 * x + .82 * z) * cos(z * .92) + .024 * sin(3.12 * x - 2.8 * z) + .014 * cos(5.2 * z + .5 * x);
    const double h = hill + ledges + ground * (.52 + .76 * w);
    const double range = 4.2 + 5.9 * noise(.021 * x, .021 * z, 673) + 1.85 * noise(.043 * x, .043 * z, 330) + h * .62;
    const double high = mix(h, max(1.23 + h * .16, range), smooth(11, 31, hypot(x, z)));
    const double bank = bankDistance(x, z);
    const double pocket = .21 * smooth(.12, 3.54, -bank);
    const double shore = kWater - .45 + .044 * sin(x * 2 + z) + .96 * smooth(-2.44, 2.52, bank) + ground * .71 - pocket;
    const double cover = smooth(.19, 1.58, off) * smooth(.24, 2.1, bank);
    const double moss = .144 * noise(x * .91, z * .91, 174) + .062 * noise(x * 2.15, z * 2.15, 327) + .028 * noise(x * 3.7, z * 3.7, 422);
    return mix(shore, high, smooth(1.6, 22, bank)) + (moss + .044) * cover;
}
double earthwork(double x, double z, double t) {
    const double mouth = smooth(.44, 1.51, x) * (1 - smooth(2.56, 3.55, x)) * (1 - smooth(.39, .98, abs(z)));
    const double spoil = (1 - smooth(.07, .55, abs(abs(z) - .94))) * (1 - smooth(.26, 1.2, abs(x - .64)));
    return t * (.27 * spoil - 1.11 * mouth);
}

Offset offset(const Block& b, double x, double z) {
    double u = x - b.x, v = z - b.z;
    if (b.half != 0) {
        const double p = clamp(b.dx * u + b.dz * v, -b.half, b.half);
        u -= b.dx * p; v -= b.dz * p;
    }
    return {u, v, hypot(u, v)};
}
const double kShape[5][2] = {{.993, .27}, {.51, .413}, {-.04, .454}, {-.584, .441}, {-.87, .291}};
double rockHeight(const Block& b, double x, double z) {
    const double u = (x - b.x) / b.r, v = (z - b.z) / b.r, d = hypot(u, v);
    const double a = std::atan2(v, u);
    const double edge = 1 + .046 * cos(3 * a + b.x * 3.1) + .034 * sin(5 * a - b.z);
    const double t = clamp(d / edge, 0, 1);
    return b.y + b.h * (1 - 1.22 * std::pow(t, 3.25) + .041 * t * sin(a * 4 + b.x) + .05 * u * sin(b.z * 3));
}
double topOf(World& world, const Block& ob, double x, double z) {
    if (ob.kind == Kind::Rock) return rockHeight(ob, x, z);
    const double a = (x - ob.x) * ob.dx + (z - ob.z) * ob.dz;
    if (abs(a) > ob.half) return -kInf;
    const double d = (x - ob.x) * ob.dz - (z - ob.z) * ob.dx;
    if (ob.fallen) {
        const double q = (a + ob.half + .93) / (2 * ob.half + .93);
        const double r = ob.r * (1 - .94 * q * q);
        if (abs(d) > r) return -kInf;
        return world.ground(ob.x + ob.dx * a, ob.z + ob.dz * a) + r * .83 + sqrt(max(0.0, r * r - d * d));
    }
    if (abs(d) > ob.r) return -kInf;
    return mix(ob.y1, ob.y2, .5 + .5 * a / ob.half) + ob.r * .83 + sqrt(max(0.0, ob.r * ob.r - d * d));
}
StemPoint stemAt(const Flex& f, double h) {
    const double length = 2.15, k = f.bend / length, l = clamp(h, 0, length);
    const double angle = k * l;
    const double u = abs(k) < .00001 ? 0 : (1 - cos(angle)) / k;
    const double v = abs(k) < .00001 ? l : sin(angle) / k;
    const double x = u + (h - l) * sin(angle), y = v + (h - l) * cos(angle);
    return {x * cos(f.turn) + y * sin(f.turn), y * cos(f.turn) - x * sin(f.turn), angle + f.turn};
}

// ------------------------------------------------------------------------------------------------ World

double World::ice(double x, double z) {
    if (cold == 0 || ground(x, z) > kIceTop) return 0;
    const double d = bankDistance(x, z);
    if (d > .68) return 0;
    const double edge = freezePoint(x, z, d, abs(channel(x, z)));
    return smooth(edge - kIceBand, edge + kIceBand, cold);
}
double World::footing(double x, double z) {
    const double y = ground(x, z);
    const double lvl = cold != 0 && y < kIceTop ? mix(y, kIceTop, ice(x, z)) : y;
    if (snow == 0) return lvl;
    const double land = y >= .72 ? 1 : max(smooth(0, .92, bankDistance(x, z)), smooth(.515, .72, y));
    return lvl + .15 * land * smooth(-.04, .91, snow - snowLine(x, z));
}
std::vector<float> World::snowField(int i, int j) {
    std::vector<float> line(33 * 33, 0.f);
    for (int di = -1; di <= 1; di++) for (int dj = -1; dj <= 1; dj++) {
        for (const Block* tree : patch(i + di, j + dj, true).trees) {
            const double u = (tree->x - i * kSpan) * 2, v = (tree->z - j * kSpan) * 2, r = 2 * (1 + tree->width * 2.7);
            for (int b = int(max(0.0, std::ceil(v - r))); b <= int(min(32.0, floor(v + r))); b++)
                for (int a = int(max(0.0, std::ceil(u - r))); a <= int(min(32.0, floor(u + r))); a++) {
                    const double shade = (tree->birch ? .14 : .29) * (1 - smooth(.16, 1, hypot(a - u, b - v) / r));
                    line[b * 33 + a] = float(max(double(line[b * 33 + a]), shade));
                }
        }
    }
    for (int a = 0; a <= 32; a++) for (int b = 0; b <= 32; b++) {
        const double x = i * kSpan + a * .5, z = j * kSpan + b * .5; const int k = b * 33 + a;
        const double path = 1 - smooth(.1, 1.26, abs(z - trail(x)));
        const double wind = .29 * noise(.51 * x, .51 * z, 701) + .15 * noise(1.37 * x, 1.37 * z, 702) + .08 * noise(2.4 * x, 2.4 * z, 703);
        line[k] = float(clamp(.37 + wind + .245 * path + line[k], .06, .82));
    }
    return line;
}
double World::snowLine(double x, double z) {
    const int i = int(floor(x / kSpan)), j = int(floor(z / kSpan));
    Surface& tile = surface(i, j);
    if (!tile.snowReady) { tile.snow = snowField(i, j); tile.snowReady = true; }
    const auto& field = tile.snow;
    const double u = (x - i * kSpan) * 2, v = (z - j * kSpan) * 2;
    const int a = int(min(31.0, floor(u))), b = int(min(31.0, floor(v))), k = b * 33 + a;
    return mix(mix(field[k], field[k + 1], u - a), mix(field[k + 33], field[k + 34], u - a), v - b);
}
World::Surface& World::surface(int i, int j) {
    auto& slot = surfaces_[{i, j}];
    if (slot) return *slot;
    std::vector<float> heights(kN * kN);
    for (int b = 0; b < kN; b++) for (int a = 0; a < kN; a++) heights[b * kN + a] = float(elevation(i * kSpan + a * kStep, j * kSpan + b * kStep));
    for (int di = -1; di <= 1; di++) for (int dj = -1; dj <= 1; dj++) {
        for (const Block* tree : patch(i + di, j + dj, true).trees) {
            const double u = (tree->x - i * kSpan) / kStep, v = (tree->z - j * kSpan) / kStep;
            const double radius = (.58 + 2.35 * tree->width) / kStep;
            for (int b = int(max(0.0, std::ceil(v - radius))); b <= int(min(64.0, floor(v + radius))); b++)
                for (int a = int(max(0.0, std::ceil(u - radius))); a <= int(min(64.0, floor(u + radius))); a++) {
                    const double d = hypot(a - u, b - v) / radius;
                    const double roll = .92 + .13 * sin(5 * std::atan2(b - v, a - u) + tree->z);
                    heights[b * kN + a] = float(heights[b * kN + a] + (.053 + .61 * tree->width) * (1 - smooth(.09, 1, d)) * roll);
                }
        }
    }
    auto out = std::make_unique<Surface>();
    out->heights.resize(129 * 129);
    auto get = [&](int a, int b) -> double {
        return a < 0 || b < 0 || a > 64 || b > 64 ? elevation(i * kSpan + a * .25, j * kSpan + b * .25) : double(heights[b * kN + a]);
    };
    // JS: (a-1)/2 with odd a is an integer; a/2 with even a too. Division of negatives stays exact here.
    auto row = [&](int a, int b) -> double {
        return a % 2 != 0 ? (.5625 * (get((a - 1) / 2, b) + get((a + 1) / 2, b)) - .0625 * (get((a - 3) / 2, b) + get((a + 3) / 2, b))) : get(a / 2, b);
    };
    for (int b = 0; b <= 128; b++) for (int a = 0; a <= 128; a++) {
        const double h = b % 2 != 0 ? .5625 * (row(a, (b - 1) / 2) + row(a, (b + 1) / 2)) - .0625 * (row(a, (b - 3) / 2) + row(a, (b + 3) / 2)) : row(a, b / 2);
        const double x = i * kSpan + a * .125, z = j * kSpan + b * .125;
        const double moss = noise(x * 2.73, z * 2.73, 73) * .041 + .015 * noise(x * 5.17, z * 5.17, 721);
        out->heights[b * 129 + a] = float(h + moss * (.24 + .76 * smooth(.25, 1.31, abs(z - trail(x)))));
    }
    slot = std::move(out);
    return *slot;
}
double World::ground(double x, double z) {
    const int i = int(floor(x / kSpan)), j = int(floor(z / kSpan));
    const auto& heights = surface(i, j).heights;
    const double u = (x - i * kSpan) * 8, v = (z - j * kSpan) * 8; const int N = 129;
    const int m = int(min(127.0, floor(u))), n = int(min(127.0, floor(v))); const double a = u - m, b = v - n; const int k = n * N + m;
    return a + b <= 1 ? heights[k] * (1 - a - b) + heights[k + 1] * a + heights[k + N] * b
                      : heights[k + N + 1] * (a + b - 1) + heights[k + 1] * (1 - b) + heights[k + N] * (1 - a);
}

const World::Patch& World::patch(int i, int j, bool far) {
    auto& slot = (far ? layouts_ : patches_)[{i, j}];
    if (slot) return *slot;
    auto out = std::make_unique<Patch>();
    out->i = i; out->j = j;
    Patch& P = *out;
    Rng rng(hash(i, j, 7385));
    auto sample = [&](double x, double z) { return far ? elevation(x, z) : ground(x, z); };
    auto owns = [&](double x, double z) { return int(floor(x / kSpan)) == i && int(floor(z / kSpan)) == j; };
    auto add = [&](Block b) -> Block* { P.blocks.push_back(std::make_unique<Block>(std::move(b))); return P.blocks.back().get(); };
    auto tree = [&](double x, double z, double r, double h, bool birch) {
        Block t; t.kind = Kind::Tree; t.x = x; t.z = z; t.r = r * 1.14; t.y = sample(x, z); t.h = h; t.birch = birch; t.width = r;
        Rng sway(hash(int32_t(floor(x * 11)), int32_t(floor(z * 11)), 924));
        t.leanX = (sway() - .5) * h * .073;
        t.leanZ = (sway() - .5) * h * .073;
        P.trees.push_back(add(std::move(t)));
    };
    auto rock = [&](double x, double z, double r, double h) {
        Block b; b.kind = Kind::Rock; b.x = x; b.z = z; b.r = r; b.y = sample(x, z); b.h = h; add(std::move(b));
    };
    auto log = [&](double x, double z, double angle, double length, double r) {
        const double dx = cos(angle), dz = sin(angle), half = length / 2;
        const double y1 = sample(x - half * dx, z - half * dz), y2 = sample(x + half * dx, z + half * dz);
        Block b; b.kind = Kind::Log; b.x = x; b.z = z; b.r = r; b.dx = dx; b.dz = dz; b.half = half;
        b.y = min(y1, y2); b.h = abs(y2 - y1) + r * 2; b.y1 = y1; b.y2 = y2; add(std::move(b));
    };
    const Pool f = pool(riverIndex((i + .5) * kSpan, (j + .5) * kSpan), jsRound(((j + .5) * kSpan - 4) / 82));
    for (int a = -4; a <= 4; a++) {
        const double x = f.lip + 1.08 - .13 * a * a, z = f.z + a * 1.35;
        if (owns(x, z)) rock(x, z, 1.34 + .16 * cos(a * 3), 3.7 + .45 * cos(a * 1.94) - .123 * a * a);
    }
    struct Special { int kind; double x, z, a, b, c; bool birch; };
    static const Special specials[] = {
        {0, -2.6, -2.83, .5, 16, 0, false}, {0, 1.7, -2.24, .39, 19, 0, false}, {0, 4.6, 3, .42, 15, 0, false}, {0, 2.4, 3.8, .18, 12, 0, true},
        {0, 11.6, -2.5, .43, 19, 0, false}, {0, 15, 2.7, .25, 13, 0, true},
        {1, 4.3, -1.34, .73, 1.01, 0, false}, {1, 3.86, -2.18, .55, .49, 0, false}, {1, 8.7, 4.7, 1.23, 1.85, 0, false}, {1, 7.5, 4.05, .63, .95, 0, false},
        {2, 6.1, .68, 1.46, 4.36, .282, false}, {1, 10.3, .04, 1.18, 1.06, 0, false}, {2, -5, -4.7, .37, 4.8, .34, false}};
    for (const auto& s : specials) {
        if (!owns(s.x, s.z)) continue;
        if (s.kind == 0) tree(s.x, s.z, s.a, s.b, s.birch);
        else if (s.kind == 1) rock(s.x, s.z, s.a, s.b);
        else log(s.x, s.z, s.a, s.b, s.c);
    }
    for (int a = 0; a < 5; a++) for (int b = 0; b < 5; b++) {
        const double x = i * kSpan + 3.2 * (a + .21 + .58 * rng()), z = j * kSpan + 3.2 * (b + .21 + .58 * rng());
        const double open = meadow(x, z), bank = bankDistance(x, z), t = rng();
        if ((x > -7 && x < 15.9 && abs(z) < 4.87) || abs(z - trail(x)) < 1.53 || bank < .79) continue;
        if (t < .78 * (1 - open)) {
            const double r = .108 + std::pow(rng(), 1.65) * .424; const bool birch = rng() < .21;
            const double h = 6 + r * 16 + rng() * 6;
            tree(x, z, birch ? r * .66 : r, h, birch);
        } else if (t > .885 && t < .98) {
            const double r = .28 + std::pow(rng(), 2) * 1.08;
            const double h = r * (.58 + rng() * .91);
            rock(x, z, r, h);
        } else if (t >= .98 && open < .48 && abs(z - trail(x)) > 3) {
            const double angle = 6.283 * rng(), length = 2 + rng() * 2.9, r = .18 + rng() * .2;
            log(x, z, angle, length, r);
        }
    }
    if (!far) {
        for (Block* t : P.trees) {
            if (t->width < .22) continue;
            const double x = t->x, z = t->z, r = t->width;
            for (int k = 0; k < 5; k++) {
                const double a = k * 2 * kPi / 5 + rng(), spanR = r * (1.9 + rng() * 1.7);
                bool have = false; RootPoint last{};
                for (int q = 0; q <= 4; q++) {
                    const double tt = q / 4.0, ff = a + .08 * sin(k + q), dx = x + cos(ff) * spanR * tt, dz = z + sin(ff) * spanR * tt;
                    const double radius = mix(r * .435, .026, tt);
                    const RootPoint point{dx, dz, ground(dx, dz) + radius * (.54 - tt * 1.12), radius};
                    if (have) t->roots.push_back({last, point});
                    last = point; have = true;
                }
            }
        }
    }
    slot = std::move(out);
    if (!far && hooks.spawned) {
        std::vector<Block*> list;
        for (auto& b : slot->blocks) list.push_back(b.get());
        hooks.spawned(i, j, list);
    }
    return *slot;
}

Block World::makeStump(const Block& tree) {
    Block stump;
    stump.kind = Kind::Stump; stump.x = tree.x; stump.z = tree.z; stump.y = tree.y; stump.r = tree.r; stump.h = kSplitHeight;
    return stump;
}
void World::breakTree(Flex& f, const Block& tree) {
    auto stump = std::make_unique<Block>(makeStump(tree));
    f.stump = stump.get();
    if (hooks.broken) hooks.broken(tree, *stump);
    broken_[{tree.x, tree.z}] = std::move(stump);
    bins_.clear();
}
void World::adoptStump(const Block& stump) {
    broken_[{stump.x, stump.z}] = std::make_unique<Block>(stump);
    bins_.clear();
}
void World::insertFallen(std::unique_ptr<Block> log) {
    Block* L = log.get();
    const double x = L->baseX, z = L->baseZ, dx = L->dx, dz = L->dz, length = L->length;
    for (int a = int(floor((min(x, x + dx * length) - 7) / 4)); a <= int(floor((max(x, x + dx * length) + 7) / 4)); a++)
        for (int b = int(floor((min(z, z + dz * length) - 7) / 4)); b <= int(floor((max(z, z + dz * length) + 7) / 4)); b++) {
            if (distance(*L, a * 4 + 2, b * 4 + 2) > 7.1) continue;
            fallenBins_[{a, b}].push_back(L);
        }
    fallen_.push_back(std::move(log));
    bins_.clear();
}
void World::adoptFallen(const Block& log) { insertFallen(std::make_unique<Block>(log)); }
std::vector<Block> World::stumps() const {
    std::vector<Block> out;
    for (const auto& [k, b] : broken_) out.push_back(*b);
    return out;
}
std::vector<Block> World::fallen() const {
    std::vector<Block> out;
    for (const auto& b : fallen_) out.push_back(*b);
    return out;
}
Block World::makeFallen(double x, double z, double dx, double dz, double r, double h) {
    const double length = h - .23 - kSplitHeight, half = length * .5;
    Block log;
    log.kind = Kind::Log; log.x = x + dx * (half + .48); log.z = z + dz * (half + .48); log.dx = dx; log.dz = dz; log.half = half;
    log.r = r; log.y = ground(x, z); log.h = 2 * r; log.fallen = true;
    log.baseX = x; log.baseZ = z; log.length = length;
    return log;
}
void World::landTree(Flex& f) {
    auto log = std::make_unique<Block>(makeFallen(f.x, f.z, f.dx, f.dz, f.width, f.h));
    f.log = log.get();
    if (hooks.landed) hooks.landed(*log);
    insertFallen(std::move(log));
}
const Block* World::find(Kind kind, double x, double z) {
    for (const Block* b : near(x, z))
        if (b->kind == kind && b->x == x && b->z == z) return b;
    if (kind == Kind::Tree)   // a broken trunk is listed as its stump: the tree itself is in its patch
        for (int i = int(std::floor(x / kSpan)) - 1; i <= int(std::floor(x / kSpan)) + 1; i++)
            for (int j = int(std::floor(z / kSpan)) - 1; j <= int(std::floor(z / kSpan)) + 1; j++)
                for (const auto& b : patch(i, j).blocks)
                    if (b->kind == kind && b->x == x && b->z == z) return b.get();
    return nullptr;
}
void World::setDen(const DenSite* site) {
    if (!site) den_.reset();
    else {
        denSite_ = *site;
        den_ = std::make_unique<Block>();
        den_->kind = Kind::Den; den_->x = site->x; den_->y = site->y; den_->z = site->z; den_->r = 1.09; den_->h = .91;
    }
    bins_.clear();
}
void World::setStructures(std::vector<Block> list) {
    structures_.clear();
    for (auto& b : list) { b.kind = Kind::Structure; structures_.push_back(std::make_unique<Block>(std::move(b))); }
    bins_.clear();
}
void World::setCliffs(std::vector<Block> list) {
    cliffs_.clear();
    for (auto& b : list) { b.kind = Kind::Cliff; cliffs_.push_back(std::make_unique<Block>(std::move(b))); }
    bins_.clear();
}
const std::vector<Block*>& World::near(double x, double z) {
    const int i = int(floor(x / 4)), j = int(floor(z / 4));
    auto it = bins_.find({i, j});
    if (it != bins_.end()) return it->second;
    std::vector<Block*> list;
    for (int a = int(floor((4.0 * i - 6) / kSpan)); a <= int(floor((4.0 * i + 10) / kSpan)); a++)
        for (int b = int(floor((4.0 * j - 6) / kSpan)); b <= int(floor((4.0 * j + 10) / kSpan)); b++)
            for (const auto& ob : patch(a, b).blocks) {
                const double extent = 4.18 + ob->r + ob->half;
                if (abs(ob->x - i * 4 - 2) < extent && abs(ob->z - j * 4 - 2) < extent) {
                    if (ob->kind == Kind::Tree) {
                        auto s = broken_.find({ob->x, ob->z});
                        list.push_back(s != broken_.end() ? s->second.get() : ob.get());
                    } else list.push_back(ob.get());
                }
            }
    if (auto f = fallenBins_.find({i, j}); f != fallenBins_.end()) list.insert(list.end(), f->second.begin(), f->second.end());
    for (auto& b : cliffs_) if (distance(*b, i * 4 + 2, j * 4 + 2) < 7.1) list.push_back(b.get());
    for (auto& b : structures_) if (distance(*b, i * 4 + 2, j * 4 + 2) < 7.1) list.push_back(b.get());
    if (den_ && abs(den_->x - i * 4 - 2) < 7.8 && abs(den_->z - j * 4 - 2) < 7.8) list.push_back(den_.get());
    return bins_[{i, j}] = std::move(list);
}
double World::support(double x, double z) {
    double h = footing(x, z);
    if (den_) {
        const auto& s = denSite_;
        const double u = x - s.workX, v = z - s.workZ;
        h += earthwork(u * s.dx + v * s.dz, v * s.dx - u * s.dz, s.progress);
    }
    for (const Block* ob : near(x, z)) {
        if (ob->kind != Kind::Tree || abs(x - ob->x) > 2 || abs(z - ob->z) > 2 || ob->roots.empty()) continue;
        for (const Root& rt : ob->roots) {
            const auto& a = rt.a; const auto& b = rt.b;
            const double dx = b.x - a.x, dz = b.z - a.z;
            const double t = clamp(((x - a.x) * dx + (z - a.z) * dz) / (dx * dx + dz * dz), 0, 1);
            const double rr = mix(a.r, b.r, t);
            const double top = rr * rr - std::pow(x - a.x - dx * t, 2) - std::pow(z - a.z - dz * t, 2);
            if (top > 0) h = max(h, mix(a.y, b.y, t) + sqrt(top));
        }
    }
    return h;
}

}  // namespace taiga::geo
