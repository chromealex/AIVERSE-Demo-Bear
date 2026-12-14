// C++ port of docs/world.js (the taiga's geometry): noise, rivers and banks, terrain elevation, the 12.5 cm ground
// surface with tree mounds and moss, seeded patches of trees / rocks / logs with roots, frost and snow footing,
// obstacle bins, broken and fallen trees, the den and building blocks. Distances in metres in the ORIGINAL world
// frame (+X is the bear's forward at yaw 0, +Z its right); TaigaWorld.h converts to map cells.
// Float32 storage where the JS uses Float32Array, so heights match the three.js game value for value.
// Presentation-independent: the simulation (taiga_core, later stages) and the view read the same functions.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace taiga::geo {

inline double clamp(double n, double l, double h) { return std::max(l, std::min(n, h)); }
inline double mix(double a, double b, double t) { return a + (b - a) * t; }
inline double smooth(double a, double b, double t) { double u = clamp((t - a) / (b - a), 0, 1); return u * u * (3 - 2 * u); }
inline double damp(double a, double b, double k, double dt) { return mix(a, b, 1 - std::exp(-k * dt)); }
inline double jsRound(double x) { return std::floor(x + 0.5); }
inline double angleGap(double a, double b) { return std::atan2(std::sin(a - b), std::cos(a - b)); }
constexpr double kPi = 3.14159265358979323846;

// randomSeed(seed): Numerical Recipes LCG, as uint32 like the JS (>>> 0).
struct Rng {
    uint32_t seed;
    explicit Rng(uint32_t s) : seed(s) {}
    double operator()() { seed = seed * 1664525u + 1013904223u; return double(seed) / 4294967296.0; }
};

uint32_t hash(int32_t i, int32_t j, int32_t s = 0);
double noise(double x, double z, int32_t seed);

constexpr double kSpan = 16, kStep = .25, kWater = .48;
constexpr int kN = 65;
double trail(double x);
double riverX(double i, double z);
double riverIndex(double x, double z);
double channel(double x, double z);
struct Pool { double x, z, lip; };
Pool pool(double i, double j);
struct Pond { double x, z; };
Pond pond(double i, double j);
double bankDistance(double x, double z);
constexpr double kIceTop = kWater + .034, kIceBand = .059;
double freezePoint(double x, double z, double d, double axis);
inline double freezePoint(double x, double z) { return freezePoint(x, z, bankDistance(x, z), std::abs(channel(x, z))); }
double waterY(double x, double z, double t, double surge = 0);
double meadow(double x, double z);
double elevation(double x, double z);
double earthwork(double x, double z, double t);

constexpr double kThinRadius = .205, kSplitHeight = .70;

enum class Kind : uint8_t { Tree, Rock, Log, Stump, Den, Structure, Cliff };

struct RootPoint { double x, z, y, r; };
struct Root { RootPoint a, b; };

struct Flex;   // a bending thin trunk (tree climb), owned by the climb plan

// One obstacle. Fields follow the JS objects; unused ones stay 0. Blocks have stable addresses (identity matters:
// skip / lastTree / lastContact compare pointers like the JS compares objects).
struct Block {
    Kind kind = Kind::Rock;
    double x = 0, z = 0, r = 0, y = 0, h = 0;
    // tree
    double width = 0, leanX = 0, leanZ = 0; bool birch = false;
    std::vector<Root> roots;          // near patches only (trees with width >= .22)
    // log (also fallen trees)
    double dx = 0, dz = 0, half = 0, y1 = 0, y2 = 0; bool fallen = false;
    // structures, cliffs, den: free tag for the module that owns them
    int tag = 0;
};

struct DenSite { double x = 0, y = 0, z = 0, workX = 0, workZ = 0, dx = 1, dz = 0, progress = 0; };

struct Flex {   // a.flex of treeRoute: thin stems bend, crack and fall
    double x = 0, y = 0, z = 0, dx = 0, dz = 0, width = 0, h = 0;
    double bend = 0, turn = 0, settle = 0, threshold = 0, time = 0, initial = 0;
    bool cracked = false, down = false, done = false;
    const Block* tree = nullptr;     // the standing trunk
    Block* stump = nullptr;          // after the break
    Block* log = nullptr;            // after it lands
};

struct Offset { double u, v, d; };
Offset offset(const Block& b, double x, double z);
inline double distance(const Block& b, double x, double z) { return offset(b, x, z).d - b.r; }
extern const double kShape[5][2];   // the bear's body outline: (forward offset, radius) circles
double rockHeight(const Block& b, double x, double z);
struct StemPoint { double along, up, angle; };
StemPoint stemAt(const Flex& f, double h);

class World {
public:
    // state shared with other modules (frost / snow from the seasons, river surge from floods)
    double cold = 0, snow = 0, surge = 0;
    void setFrost(double amount, double pack = 0) { cold = clamp(amount, 0, 1); snow = clamp(pack, 0, 1); }
    double level(double x, double z) const { return kWater + (surge != 0 && bankDistance(x, z) < 3.4 ? surge : 0); }
    bool flooded(double x, double z) { return surge > 0 && bankDistance(x, z) < 3.4 && ground(x, z) < kWater + surge; }
    double ice(double x, double z);
    double footing(double x, double z);
    double snowLine(double x, double z);
    double ground(double x, double z);
    double support(double x, double z);
    const std::vector<Block*>& near(double x, double z);
    // distance from (x, z) to the nearest obstacle edge of near(x, z) (negative inside one; 1e9 when none):
    // trunks, rocks, logs as capsules, stumps, fallen trees, the den and structures, as the bear collides with them
    double clearance(double x, double z) {
        double best = 1e9;
        for (const Block* ob : near(x, z)) best = std::min(best, distance(*ob, x, z));
        return best;
    }

    struct Patch { int i, j; std::vector<std::unique_ptr<Block>> blocks; std::vector<Block*> trees; };
    const Patch& patch(int i, int j, bool far = false);

    // world edits by other modules
    void setDen(const DenSite* site);                         // null: no den
    void setStructures(std::vector<Block> list);              // kind Structure
    void setCliffs(std::vector<Block> list);                  // kind Cliff
    void breakTree(Flex& f, const Block& tree);
    void landTree(Flex& f);
    bool broken(const Block& tree) const { return broken_.count({tree.x, tree.z}) != 0; }
    const DenSite* den() const { return den_ ? &denSite_ : nullptr; }
    template <class F> void eachFallen(F&& f) const { for (auto& b : fallen_) f(*b); }
    template <class F> void eachStump(F&& f) const { for (auto& [k, b] : broken_) f(*b); }
    // Saves: every breakTree / landTree in order (1, tree x, z | 2, x, z, dx, dz, width, h); replay() rebuilds the
    // stumps and fallen trees of a fresh world from it.
    const std::vector<double>& edits() const { return edits_; }
    void replay(const std::vector<double>& log);
    // The block of this kind exactly at (x, z) among near(x, z) (stumps, fallen trees, structures included), or null.
    const Block* find(Kind kind, double x, double z);

private:
    struct Surface { std::vector<float> heights; std::vector<float> snow; bool snowReady = false; };
    Surface& surface(int i, int j);
    std::vector<float> snowField(int i, int j);
    using Key = std::pair<int, int>;
    std::map<Key, std::unique_ptr<Patch>> layouts_, patches_;
    std::map<Key, std::unique_ptr<Surface>> surfaces_;
    std::map<Key, std::vector<Block*>> bins_;
    std::map<std::pair<double, double>, std::unique_ptr<Block>> broken_;   // stumps by tree position
    std::vector<std::unique_ptr<Block>> fallen_;
    std::map<Key, std::vector<Block*>> fallenBins_;
    std::vector<std::unique_ptr<Block>> structures_, cliffs_;
    std::unique_ptr<Block> den_;
    DenSite denSite_;
    std::vector<double> edits_;
};

double topOf(World& world, const Block& ob, double x, double z);

}  // namespace taiga::geo
