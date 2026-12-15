// C++ port of the bear controller of tools/aiverse/reference/world.js (player(world) and its helpers): walking, sprinting, turning, the
// swept-body collision against trunks / rocks / logs, impacts and recoil, A* detours around obstacles, climbing over
// rocks and logs, standing on big boulders, jumping on the run, rearing up a trunk and riding a thin stem until it
// snaps and falls. Same constants, same order of operations, double precision like the JS numbers.
// World frame of tools/aiverse/reference/world.js: forward of yaw is (cos yaw, -sin yaw).
#pragma once
#include "World.h"
#include <string>
#include <vector>

namespace taiga::bear {

using geo::Block;
using geo::World;

// controls(): forward / turn in [-1, 1], run = Shift, aim = right mouse (manual steering)
struct Input { double forward = 0, turn = 0; bool run = false, aim = false; };

enum class Stage : uint8_t { None, Rear, Ascend, Rest, Back, Snap, Align, Up, Perch, Down, Gather, Launch, Land };

struct Lane { bool front = false; int side = 0; double off = 0; std::vector<double> stops; };

// p.climb: one of a route over a rock / log (with lanes for paw placement), a jump or a tree climb.
struct Climb {
    bool tree = false, jump = false;
    const Block* ob = nullptr;
    double x = 0, z = 0, dx = 0, dz = 0, D = 0, radius = 0, exit = 0, yaw = 0, startYaw = 0;
    bool stand = false, rushing = false;
    Stage stage = Stage::None;
    double elapsed = 0;
    // route
    std::vector<Lane> lanes;
    double d = 0, bodyLift = 0; int direction = 1;
    // jump
    double load = 0, start = 0, end = 0, origin = 0, height = 0, duration = 0, speed = 0, phase = 0, t = 0, weight = 0, lift = 0;
    // tree
    bool hasFlex = false;
    geo::Flex flex;
    double startX = 0, startZ = 0, base = 0, climbHeight = 0, grip = 0, bark = 0, rise = 0, progress = 0;
    struct { double x = 0, y = 0, z = 0, angle = 0; } release;
    double dropTime = 0, fall = 0; bool landed = false;
};

struct Pose {
    double x = 0, z = 0, y = 0, yaw = 0, speed = 0, turn = 0, clock = 0, phase = .13;
    double impact = 0, force = 0; int side = 0, front = 0; geo::Kind kind = geo::Kind::Rock; bool hit = false;
    double recoil = 0, gait = 0, drive = 0, steer = 0, travel = 0; int hitCount = 0;
    double tilt = 0, run = 0, stride = 1.247, land = 0; int landings = 0, snaps = 0, crashes = 0;
    double assist = 0, hitX = 0, hitY = 0, hitZ = 0;
    bool hasClimb = false; Climb climb;
    bool endedClimb = false;
    // set by other systems (den digging / gestures / old age / swimming)
    bool working = false, signal = false, aligning = false;
    double oldAge = 0, swimming = 0;
};

struct Waypoint { double x, z; };
struct Bypass {
    double heading = 0; int sign = 0;
    std::vector<Waypoint> waypoints;   // front first
    const Block* block = nullptr;
    bool escape = false;
    double check = 0, x = 0, z = 0;
};

class Controller {
public:
    Pose p;
    void place(World& world, double x, double z, double yaw) { p.x = x; p.z = z; p.yaw = yaw; p.y = world.footing(x, z); }
    // step(dt, input): ceil(dt * 90) substeps, like the JS frame loop
    void step(World& world, double dt, const Input& input);
    // Saves: the whole controller as numbers (block references by kind and position); load() needs the world with
    // its stumps and fallen logs adopted first. load returns false on a malformed record (the controller is left as it was).
    std::vector<double> save() const;
    bool load(World& world, const std::vector<double>& data);

private:
    void tick(World& world, double dt, const Input& input);
    const Block* lastTree_ = nullptr; double retreat_ = 0, stalled_ = 0;
    const Block* lastContact_ = nullptr; double contactTime_ = 0, cooldown_ = 0, scanAt_ = 0, impulseX_ = 0, impulseZ_ = 0;
    bool hasBypass_ = false; Bypass bypass_;
};

// exposed for tests and other modules
struct Hit { const Block* block = nullptr; double depth = 0, nx = 0, nz = 0, f = 0; };
bool overlap(World& world, double x, double z, double angle, const Block* skip, Hit* out);
bool findRoute(World& world, const Pose& p, bool running, Climb& out);
// boom(world, a, b, skip): the camera boom swept against trunks, boulders, fallen logs and slopes
double boom(World& world, double ax, double ay, double az, double bx, double by, double bz, const Block* skip = nullptr);

}  // namespace taiga::bear
