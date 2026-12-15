// Port of the bear controller of tools/aiverse/reference/world.js. Function by function, same names as the JS (see Bear.h).
#include "Bear.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace taiga::bear {
namespace {

using namespace geo;
using std::abs; using std::cos; using std::sin; using std::sqrt; using std::exp; using std::hypot; using std::max; using std::min;
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kPi = geo::kPi;

bool isTree(const Block* b) { return b->kind == Kind::Tree; }

// overlap(world, x, z, angle, skip): the deepest of the body circles inside an obstacle
bool overlapImpl(World& world, double x, double z, double angle, const Block* skip, Hit* out) {
    const double c = cos(angle), s = sin(angle);
    bool any = false; Hit hit;
    for (const Block* block : world.near(x, z)) {
        if (block == skip) continue;
        for (const auto& sh : kShape) {
            const double f = sh[0], r = sh[1];
            const Offset o = offset(*block, x + c * f, z - s * f);
            const double depth = r + block->r - o.d;
            if (depth > 0 && (!any || depth > hit.depth)) {
                any = true;
                const double d = o.d != 0 ? o.d : 1;
                hit = {block, depth, o.u / d, o.v / d, f};
            }
        }
    }
    if (any && out) *out = hit;
    return any;
}
bool overlaps(World& w, double x, double z, double a, const Block* skip = nullptr) { return overlapImpl(w, x, z, a, skip, nullptr); }

void snap(World& world, Pose& p, Climb& a) {
    Flex& f = a.flex;
    a.stage = Stage::Snap; a.elapsed = 0;
    a.release = {p.x, p.y, p.z, p.tilt};
    f.cracked = true; f.time = 0; f.initial = f.bend;
    p.snaps++;
    world.breakTree(f, *a.ob);
}

void advanceFall(World& world, Pose& p, Climb& a, double dt) {
    Flex& f = a.flex;
    const auto start = a.release;
    a.elapsed += dt;
    const double t = f.time = a.elapsed;
    // Angular acceleration increases until the crown hits the ground.
    const double duration = .76 + .019 * f.h;
    const double q = min(1.0, t / duration), bounce = max(0.0, t - duration);
    f.turn = (kPi * .5) * (q * .14 + .86 * q * q) - .079 * sin(19 * bounce) * exp(-9 * bounce);
    f.bend = f.initial * (1 - smooth(0, .71, q));
    f.settle = smooth(.74, 1, q);
    if (q == 1 && !f.down) { f.down = true; world.landTree(f); p.crashes++; }
    // Release the front grips, spring back from the break and absorb the landing.
    const double u = min(1.0, t / a.dropTime), back = 1 - std::pow(1 - u, 1.54);
    p.x = mix(start.x, a.startX, back); p.z = mix(start.z, a.startZ, back);
    p.y = mix(start.y, a.base, u * u) + .065 * sin(kPi * u);
    p.tilt = start.angle * (1 - smooth(.03, .93, u));
    a.grip = 1 - smooth(0, .31, u);
    a.fall = u;
    p.drive = 0; p.gait = 0;
    if (u == 1 && !a.landed) { a.landed = true; p.land = .18; p.landings++; }
    if (bounce > .31) {
        f.turn = kPi * .5; f.done = true;
        p.hasClimb = false; p.tilt = 0; p.endedClimb = true;
    }
}

bool treeRoute(World& world, const Pose& p, const Block* ob, Climb& out) {
    if (ob->width == 0 || ob->h < 4) return false;
    const double dx = ob->x - p.x, dz = ob->z - p.z, D = hypot(dx, dz);
    const double gap = angleGap(std::atan2(-dz, dx), p.yaw);
    if (D - ob->r > 1.49 || D - ob->r < .84 || abs(gap) > .26) return false;
    const double yaw = p.yaw + gap;
    for (int j = 0; j <= 5; j++)
        if (overlaps(world, p.x, p.z, p.yaw + gap * j / 5, ob)) return false;
    const double x = dx / D, z = dz / D;
    for (int j = 1; j <= 6; j++) {
        const double l = D - j * (D - ob->width) / 6;
        for (const Block* other : world.near(ob->x - l * x, ob->z - l * z))
            if (other != ob && distance(*other, ob->x - l * x, ob->z - l * z) < .5) return false;
    }
    Climb a;
    a.tree = true; a.ob = ob;
    if (ob->width <= kThinRadius) {
        a.hasFlex = true;
        Flex& f = a.flex;
        f.x = ob->x; f.y = ob->y; f.z = ob->z; f.dx = x; f.dz = z; f.width = ob->width; f.h = ob->h;
        f.threshold = .86 + .93 * std::pow(ob->width / kThinRadius, 2);
        f.tree = ob;
    }
    a.startX = p.x; a.startZ = p.z; a.dx = x; a.dz = z; a.D = D; a.radius = ob->r; a.startYaw = p.yaw; a.yaw = yaw; a.base = p.y;
    a.climbHeight = min(4.3, ob->h * .32); a.grip = 0; a.bark = ob->width; a.rise = 0; a.progress = 0;
    a.stage = Stage::Rear; a.elapsed = 0; a.direction = 1;
    out = std::move(a);
    return true;
}

void advanceTree(World& world, Pose& p, Climb& a, double dt, const Input& input) {
    if (a.stage == Stage::Snap) return advanceFall(world, p, a, dt);
    const double prev = a.progress, limit = .94 + a.climbHeight / 1.49;
    a.elapsed += dt;
    if (a.stage == Stage::Rest) {
        if (a.elapsed > .62 || input.forward < .01) { a.stage = Stage::Back; a.direction = -1; }
    } else {
        if (a.direction > 0 && prev > .95 && (input.forward < .04 || abs(input.turn) > .65)) { a.direction = -1; a.stage = Stage::Back; }
        a.progress = clamp(prev + dt * a.direction * (a.direction < 0 ? 1.13 : 1), 0, limit);
        if (a.progress >= limit) { a.elapsed = 0; a.stage = Stage::Rest; }
        else if (a.progress > .94 && a.direction > 0) a.stage = Stage::Ascend;
    }
    const double t = a.progress, u = smooth(.08, .94, t);
    const double v = clamp((t - .94) / (limit - .94), 0, 1);
    a.rise = a.climbHeight * v;
    const double angle = p.tilt = u * kPi * .5;
    const double bend = u * std::pow((1.31 + a.rise) / a.ob->h, 2);
    const double diameter = a.ob->width * (1.027 - .94 * bend);
    const double reach = diameter * .84 + (a.D - diameter * .84) * std::pow(cos(angle), 2);
    p.yaw = mix(a.startYaw, a.yaw, smooth(0, .27, t));
    p.x = a.ob->x - a.dx * reach + bend * a.ob->leanX; p.z = a.ob->z - a.dz * reach + bend * a.ob->leanZ;
    p.y = mix(a.base, a.ob->y, u) + 1.08 * sin(angle) + a.rise;
    if (a.hasFlex) {
        Flex& f = a.flex;
        const double load = clamp((a.rise + .33 * u) / (f.threshold + .33), 0, 1);
        f.bend = (.51 + .12 * (1 - f.width / kThinRadius)) * u * load * (.93 + .07 * sin(8 * t));
        const StemPoint center = stemAt(f, 1.08 + a.rise - kSplitHeight);
        p.x += center.along * a.dx; p.z += center.along * a.dz;
        p.y += center.up - (1.08 + a.rise - kSplitHeight) + diameter * .84 * sin(center.angle);
        p.tilt -= center.angle;
        if (a.rise >= f.threshold && a.direction > 0) {
            a.dropTime = sqrt(2 * max(.3, p.y - a.base) / 9.81);
            snap(world, p, a);
        }
    }
    a.bark = diameter; a.grip = u;
    const double delta = abs(t - prev);
    p.drive = a.direction; p.steer = 0; p.travel += delta * 1.46; p.phase += delta * 1.67;
    p.gait = damp(p.gait, delta > 0 ? .76 : 0, 10, dt);
    if (t <= 0 && a.direction < 0) { p.hasClimb = false; p.tilt = 0; p.gait = 0; p.drive = 0; p.endedClimb = true; }
}

bool route(World& world, const Pose& p, const Block* ob, Climb& out) {
    if (isTree(ob)) return treeRoute(world, p, ob, out);
    if (ob->kind == Kind::Stump || ob->kind == Kind::Den || ob->kind == Kind::Structure || ob->h > 1.28) return false;
    const bool log = ob->kind == Kind::Log;
    double x = ob->x, z = ob->z;
    if (log) {
        const double along = clamp((p.x - x) * ob->dx + (p.z - z) * ob->dz, -ob->half + .39, ob->half - .39);
        x += along * ob->dx; z += along * ob->dz;
    }
    double dx = x - p.x, dz = z - p.z;
    const double D = hypot(dx, dz);
    if (D - ob->r > 1.53 || D < .1) return false;
    dx /= D; dz /= D;
    const double yaw = std::atan2(-dz, dx), gap = angleGap(yaw, p.yaw);
    if (abs(gap) > (log ? .74 : .53)) return false;
    const double across = log ? abs(dx * ob->dz - dz * ob->dx) : 1;
    if (across < .58) return false;
    const double radius = ob->r / across, exit = radius + 1.52;
    const double maxRise = topOf(world, *ob, x, z) - world.ground(p.x, p.z);
    if (maxRise > 1.46 || maxRise < .07) return false;
    // Check the whole swept body, including the landing. Only the chosen
    // obstacle is excluded. No teleport through a second trunk or boulder.
    for (int i = 0; i < 8; i++)
        if (overlaps(world, p.x, p.z, p.yaw + gap * i / 7, ob)) return false;
    for (double d = -D; d <= exit + .11; d += .105)
        if (overlaps(world, x + dx * d, z + dz * d, yaw, ob)) return false;
    if (log) {
        for (int s : {-1, 1})
            if (abs((x - ob->x + dx * exit) * ob->dx + (z - ob->z + dz * exit) * ob->dz) < ob->half &&
                distance(*ob, x + dx * exit + dz * s * .21, z + dz * exit - dx * s * .21) < 1.07) return false;
    }
    Climb a;
    a.ob = ob; a.x = x; a.z = z; a.dx = dx; a.dz = dz; a.D = D; a.radius = radius; a.exit = exit;
    a.yaw = p.yaw + gap; a.startYaw = p.yaw; a.stand = ob->kind == Kind::Rock && ob->r >= .86;
    out = std::move(a);
    return true;
}

// Reuse the swept route, including its body and landing clearance checks.
// Fit a ballistic arc to the actual profile, allowing for sloped approaches.
bool jumpPlan(World& world, const Pose& p, const Climb& plan, Climb& out) {
    const Block* ob = plan.ob;
    const double x = plan.x, z = plan.z, dx = plan.dx, dz = plan.dz, D = plan.D, exit = plan.exit;
    if ((ob->kind != Kind::Rock && ob->kind != Kind::Log) || ob->h > 1.22 || D + exit > 5.65) return false;
    const double endX = x + exit * dx, endZ = z + exit * dz, end = world.ground(endX, endZ);
    if (abs(end - p.y) > .86) return false;
    for (const auto& sh : kShape) {
        const double f = sh[0], r = sh[1];
        for (double s : {-r, r}) {
            const double u = endX + dx * f - dz * s, v = endZ + dz * f + dx * s;
            if (abs(world.ground(u, v) - end) > .49) return false;
        }
    }
    auto crown = [&](double u, double v) {
        return ob->kind == Kind::Rock && distance(*ob, u, v) > ob->r * .08 ? -kInf : topOf(world, *ob, u, v);
    };
    const double length = D + exit, load = .064;
    const double start = world.ground(p.x + length * load * dx, p.z + length * load * dz);
    const double speed = clamp(p.speed, 4.65, 5.1);
    double height = max(.54, 9.81 / 8 * std::pow(length * (1 - load) / speed, 2));
    for (int i = 1; i < 40; i++) {
        const double t = i / 40.0, d = length * mix(load, 1, t) - D;
        for (double side : {-.23, 0.0, .23}) {
            const double u = x + dx * d - dz * side, v = z + dz * d + dx * side;
            const double top = crown(u, v);
            const double level = max(world.ground(u, v) - .08, top + .19);
            height = max(height, (level - mix(start, end, t)) / (4 * t * (1 - t)));
        }
    }
    const double duration = sqrt(8 * height / 9.81) / (1 - load);
    if (height > 1.55 || length / duration < 3.28) return false;
    out = plan;
    out.jump = true; out.stand = false; out.stage = Stage::Gather; out.elapsed = 0; out.load = load; out.start = start; out.end = end;
    out.origin = p.y; out.height = height; out.duration = duration; out.speed = length / duration; out.phase = p.phase;
    out.t = 0; out.weight = 0; out.lift = 0;
    return true;
}

void advanceJump(Pose& p, Climb& a, double dt) {
    a.elapsed += dt;
    const double progress = min(1.0, a.elapsed / a.duration);
    const double t = a.t = clamp((progress - a.load) / (1 - a.load), 0, 1);
    a.stage = progress < a.load ? Stage::Gather : t < .5 ? Stage::Launch : Stage::Land;
    a.weight = smooth(0, a.load + .11, progress) * (1 - smooth(.86, 1, t));
    a.lift = 4 * t * (1 - t) * a.height;
    const double d = mix(-a.D, a.exit, progress);
    const double x = a.x + a.dx * d, z = a.z + a.dz * d;
    p.travel += hypot(x - p.x, z - p.z);
    p.x = x; p.z = z;
    p.yaw = mix(a.startYaw, a.yaw, smooth(0, .24, progress));
    p.y = progress < a.load ? mix(a.origin, a.start, progress / a.load) : mix(a.start, a.end, t) + a.lift;
    p.speed = a.speed; p.drive = 1; p.steer = 0; p.gait = 1; p.run = 1; p.stride = 2.19;
    // Resume the gallop on the next forepaw contact without cycling in midair.
    p.phase = mix(a.phase, std::ceil(a.phase + .23) + .48, progress);
    if (progress >= 1) { p.hasClimb = false; p.endedClimb = true; p.land = .18; p.landings++; }
}

void startRoute(World& world, Pose& p, Climb& plan, const Input& input) {
    plan.rushing = p.speed > 1.95;
    if (plan.tree) {
        p.climb = std::move(plan); p.hasClimb = true;
        p.speed = p.turn = p.impact = p.recoil = p.run = 0;
        return;
    }
    if (input.run && plan.rushing) {
        Climb jump;
        if (jumpPlan(world, p, plan, jump)) {
            p.climb = std::move(jump); p.hasClimb = true;
            p.turn = p.impact = p.recoil = 0;
            return;
        }
    }
    const double D = plan.D, exit = plan.exit, r = plan.radius;
    std::vector<Lane> lanes;
    for (bool front : {true, false})
        for (int side : {-1, 1}) {
            const double off = front ? .473 : -.698;
            const double first = -D + off, last = exit + off;
            std::vector<double> stops{first};
            auto insert = [&](double to) {
                const double from = stops.back();
                const int n = int(std::ceil((to - from) / .79));
                for (int j = 1; j <= n; j++) stops.push_back(mix(from, to, double(j) / n));
            };
            if (-r - .29 > first + .16) insert(-r - .29);
            if (plan.ob->kind == Kind::Log) stops.push_back(-.045);
            else {
                const double width = r * .53;
                if (plan.stand) { insert(-width); insert(width); }
                else { insert(-width); if (r > .5) insert(width); }
            }
            if (r + .23 < last - .16) insert(r + .23);
            insert(last);
            lanes.push_back({front, side, off, std::move(stops)});
        }
    p.climb = std::move(plan); p.hasClimb = true;
    p.climb.lanes = std::move(lanes);
    p.climb.stage = Stage::Align; p.climb.elapsed = 0; p.climb.d = -D; p.climb.direction = 1; p.climb.bodyLift = 0;
    p.speed = p.turn = p.impact = p.recoil = p.run = 0;
}

void advanceRoute(World& world, Pose& p, double dt, const Input& input) {
    Climb& a = p.climb;
    if (a.jump) return advanceJump(p, a, dt);
    if (a.tree) return advanceTree(world, p, a, dt, input);
    a.elapsed += dt;
    if (a.stage == Stage::Align) {
        const double align = a.rushing ? .14 : .24;
        p.yaw = mix(a.startYaw, a.yaw, smooth(0, align, a.elapsed));
        p.gait = damp(p.gait, 0, 15, dt);
        if (a.elapsed < align) return;
        a.stage = Stage::Up; a.elapsed = 0;
    }
    const double was = a.d;
    if (a.stage == Stage::Perch) {
        if (a.elapsed > .12 && (abs(input.forward) > .11 || abs(input.turn) > .18)) {
            a.direction = input.forward < 0 ? -1 : 1;
            a.stage = Stage::Down; a.elapsed = 0;
        }
    } else {
        const double rate = clamp(1.47 - .32 * a.ob->h, .86, 1.45) * (input.run ? 1.62 : 1);
        a.d += a.direction * dt * rate * mix(.55, 1, smooth(0, .22, a.elapsed));
        if (a.stand && a.stage == Stage::Up && a.d >= 0) { a.d = 0; a.stage = Stage::Perch; a.elapsed = 0; }
        if (!a.stand && a.d > 0) a.stage = Stage::Down;
    }
    const bool done = a.d >= a.exit || (a.d <= -a.D && a.direction < 0);
    a.d = clamp(a.d, -a.D, a.exit);
    p.x = a.x + a.dx * a.d; p.z = a.z + a.dz * a.d;
    const double moved = abs(a.d - was);
    p.travel += moved; p.phase += moved / 1.26;
    p.gait = damp(p.gait, moved > 0 ? .76 : 0, 10, dt);
    p.drive = a.direction; p.steer = 0;
    const double base = world.ground(p.x, p.z);
    // The shoulders rise before the pelvis. Smooth the envelope separately
    // from the paw contacts to keep the belly above a narrow log.
    const double top = max(world.support(a.x, a.z), topOf(world, *a.ob, a.x, a.z));   // a.point(0, 0)
    auto level = [&](double rel) {
        const double d = a.d + rel, w = a.ob->kind == Kind::Log ? .63 : .53;
        const double h = world.ground(a.x + a.dx * d, a.z + a.dz * d);
        const double weight = 1 - smooth(max(.055, a.radius * .65), a.radius + w, abs(d));
        return mix(h, max(h, top), weight);
    };
    const double front = level(.48), rear = level(-.61);
    a.bodyLift = max(0.0, (front + rear) * .5 - base);
    p.y = (front + rear) * .5;
    if (done) { p.hasClimb = false; p.gait = 0; p.drive = 0; p.y = base; p.endedClimb = true; }
}

// Plan a short detour only when the swept body is about to meet a solid.
// Work in the player's original heading so that passing a corner doesn't
// change the intended direction, even when backing away from a wall.
bool detour(World& world, const Pose& p, double heading, int sign, const Block* block, bool compact, bool escape, Bypass& out) {
    const double c = cos(heading) * sign, s = sin(heading) * sign, step = .36;
    const double extent = block->r + (block->half != 0 ? block->half * abs(block->dx * c - block->dz * s) : 0);
    const double beyond = (block->x - p.x) * c - (block->z - p.z) * s + extent + 1.6;
    const int end = int(clamp(std::ceil(beyond / step), 11, 18));
    const int center = escape ? 21 : 15, width = center * 2 + 1, low = escape ? -24 : compact ? -8 : -5;
    const double facing = escape ? p.yaw : heading, fx = cos(facing), fz = -sin(facing);
    std::vector<int8_t> cache(size_t((end - low + 1) * width), 0);
    auto index = [&](int i, int j) { return size_t((i - low) * width + j + center); };
    auto point = [&](double u, double v) { return Waypoint{p.x + c * u + s * v, p.z - s * u + c * v}; };
    // The full outline must fit even when a turn is too tight and the bear
    // needs to sidestep. Leave a little more room for the shoulders on bends.
    auto fits = [&](double x, double z, double margin) {
        for (const Block* ob : world.near(x, z)) {
            if (compact) {
                if (distance(*ob, x, z) < .52 + margin) return false;
                continue;
            }
            const double r = ob->r + margin;
            const double u = ob->x - x, v = ob->z - z;
            if (abs(u) > 1.3 + r + ob->half || abs(v) > 1.3 + r + ob->half) continue;
            for (const auto& sh : kShape) {
                const double f = sh[0], w = sh[1];
                double a = u - fx * f, b = v - fz * f;
                if (ob->half != 0) {
                    const double t = clamp(a * ob->dx + b * ob->dz, -ob->half, ob->half);
                    a -= t * ob->dx; b -= t * ob->dz;
                }
                if (a * a + b * b < (w + r) * (w + r)) return false;
            }
        }
        return true;
    };
    auto free = [&](int i, int j) {
        const size_t k = index(i, j);
        if (!cache[k]) {
            const Waypoint q = point(i * step, j * step);
            cache[k] = fits(q.x, q.z, escape ? .007 : min(.095, .029 * (abs(i) + abs(j)))) ? 1 : -1;
        }
        return cache[k] > 0;
    };
    struct Node { int i, j; double x, z, g, f; int prev; };
    std::vector<Node> nodes{{0, 0, p.x, p.z, 0, 0, -1}};
    std::vector<int> open{0};
    std::vector<double> cost(cache.size(), kInf);
    cost[index(0, 0)] = 0;
    int finish = -1, edge = -1;
    double best = kInf;
    for (int n = 0; n < (escape ? 1650 : 440) && !open.empty(); n++) {
        size_t id = 0;
        for (size_t k = 1; k < open.size(); k++) if (nodes[size_t(open[k])].f < nodes[size_t(open[id])].f) id = k;
        const int ai = open[id];
        const Node a = nodes[size_t(ai)];
        open[id] = open.back(); open.pop_back();
        if (a.f >= best) break;
        if (a.g > cost[index(a.i, a.j)]) continue;
        if (abs(a.j) == center && (edge < 0 || a.i > nodes[size_t(edge)].i)) edge = ai;
        if (a.i == end) {
            const double score = a.g + abs(a.j) * 1.4;
            if (score < best) { best = score; finish = ai; }
            continue;
        }
        for (int di = 1; di >= -1; di--)
            for (int dj = -1; dj <= 1; dj++) {
                const int i = a.i + di, j = a.j + dj;
                if ((!di && !dj) || i < low || abs(j) > center) continue;
                const size_t k = index(i, j);
                const double g = a.g + (di && dj ? 1.414 : 1) + .014 * abs(j) + (di < 0 ? .45 : 0);
                if (g >= cost[k] || !free(i, j)) continue;
                if (di && dj && !free(a.i, j) && !free(i, a.j)) continue;
                cost[k] = g;
                const Waypoint q = point(i * step, j * step);
                nodes.push_back({i, j, q.x, q.z, g, g + end - i + .4 * abs(j), ai});
                open.push_back(int(nodes.size() - 1));
            }
    }
    // A turnable body fits around tighter bends than a rigid outline.
    // On a very long bank or fence follow its edge and look again further along.
    if (finish < 0 && !escape && !compact) return detour(world, p, heading, sign, block, false, true, out);
    if (finish < 0) finish = edge;
    if (finish < 0 && escape) return detour(world, p, heading, sign, block, true, false, out);
    if (finish < 0) return false;
    std::vector<int> path;
    for (int a = finish; a >= 0; a = nodes[size_t(a)].prev) path.push_back(a);
    // Remove grid corners only where the complete body can travel the shortcut.
    std::vector<Waypoint> waypoints;
    for (int i = int(path.size()) - 1; i > 0;) {
        const Node& a = nodes[size_t(path[size_t(i)])];
        int j = 0;
        for (; j < i - 1; j++) {
            const Node& b = nodes[size_t(path[size_t(j)])];
            const int count = int(std::ceil(hypot(a.x - b.x, a.z - b.z) / .15));
            bool ok = true;
            for (int k = 1; k < count && ok; k++) {
                const double t = double(k) / count;
                if (!fits(mix(a.x, b.x, t), mix(a.z, b.z, t), escape ? .007 : min(.075, .018 * k))) ok = false;
            }
            if (ok) break;
        }
        const Node& w = nodes[size_t(path[size_t(j)])];
        waypoints.push_back({w.x, w.z});
        i = j;
    }
    out = Bypass{heading, sign, std::move(waypoints), block, escape, p.clock + .52, p.x, p.z};
    return true;
}

const Block* blocker(World& world, const Pose& p, int sign, bool running) {
    const double dx = cos(p.yaw) * sign, dz = -sin(p.yaw) * sign;
    for (double d = .15; d <= (running ? 1.96 : 1.21); d += .15) {
        Hit hit;
        if (!overlapImpl(world, p.x + d * dx, p.z + d * dz, p.yaw, nullptr, &hit)) continue;
        const Block* b = hit.block;
        // Leave the last step to the climbing / jumping solver. A failed
        // landing check there will still allow a detour before impact.
        if (sign > 0 && d > .23 &&
            ((b->kind == Kind::Rock && b->h <= 1.28) ||
             (b->kind == Kind::Log && b->h <= 1.28 && abs(dx * b->dz - dz * b->dx) > .58) ||
             (b->kind == Kind::Tree && !running && b->width != 0 && abs((b->x - p.x) * dz - (b->z - p.z) * dx) < .65)))
            return nullptr;
        return b;
    }
    return nullptr;
}

int jsSign(double v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

}  // namespace

bool overlap(World& world, double x, double z, double angle, const Block* skip, Hit* out) { return overlapImpl(world, x, z, angle, skip, out); }

bool findRoute(World& world, const Pose& p, bool running, Climb& out) {
    if (p.hasClimb) return false;
    // A collision can slow a sprint instantly, while releasing sprint leaves momentum.
    const bool canClimbTree = !running && p.speed <= 1.34 && p.run < .15;
    bool found = false; double score = kInf;
    const std::vector<Block*> list = world.near(p.x, p.z);   // copy: route() may rebuild other bins
    for (const Block* ob : list) {
        if (isTree(ob) && !canClimbTree) continue;
        if (distance(*ob, p.x, p.z) > 1.53) continue;
        Climb r;
        if (!route(world, p, ob, r)) continue;
        const double cost = r.D - r.radius + 1.36 * abs(angleGap(p.yaw, r.yaw));
        if (cost < score) { score = cost; out = std::move(r); found = true; }
    }
    return found;
}

double boom(World& world, double ax, double ay, double az, double bx, double by, double bz, const Block* skip) {
    const double length = std::sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay) + (bz - az) * (bz - az));
    for (double d = .28; d < length; d += .105) {
        const double t = d / length, x = mix(ax, bx, t), z = mix(az, bz, t), y = mix(ay, by, t);
        if (y < world.footing(x, z) + .24) return max(.16, d - .23);
        for (const Block* ob : world.near(x, z)) {
            if (ob == skip || distance(*ob, x, z) >= .28) continue;
            if (y >= (ob->fallen ? world.ground(x, z) : ob->y) + ob->h + .26) continue;
            if (ob->kind == Kind::Rock && y > rockHeight(*ob, x, z) + .29) continue;
            return max(.16, d - .22);
        }
    }
    return length;
}

namespace {
struct Out {
    std::vector<double> v;
    template <class T> void operator()(T x) { v.push_back(double(x)); }
    void ref(const Block* b) { if (!b) v.insert(v.end(), {-1, 0, 0}); else v.insert(v.end(), {double(int(b->kind)), b->x, b->z}); }
};
struct In {
    World& world; const std::vector<double>& v; size_t i = 0; bool ok = true;
    double next() { if (i >= v.size()) { ok = false; return 0; } return v[i++]; }
    template <class T> void operator()(T& x) { x = T(next()); }
    void ref(const Block*& b) {
        const double k = next(), x = next(), z = next();
        if (k < 0) { b = nullptr; return; }
        b = world.find(Kind(int(k)), x, z);
        if (!b) ok = false;
    }
    void ref(Block*& b) { const Block* c = nullptr; ref(c); b = const_cast<Block*>(c); }
};
// One field list for both directions.
template <class A, class P, class C, class B>
void fields(A& a, P& p, C& c, B&& by) {
    a(p.x); a(p.z); a(p.y); a(p.yaw); a(p.speed); a(p.turn); a(p.clock); a(p.phase); a(p.impact); a(p.force); a(p.side); a(p.front);
    auto kind = int(p.kind); a(kind); p.kind = Kind(kind);
    a(p.hit); a(p.recoil); a(p.gait); a(p.drive); a(p.steer); a(p.travel); a(p.hitCount); a(p.tilt); a(p.run); a(p.stride);
    a(p.land); a(p.landings); a(p.snaps); a(p.crashes); a(p.assist); a(p.hitX); a(p.hitY); a(p.hitZ); a(p.hasClimb); a(p.endedClimb);
    if (p.hasClimb) {
        a(c.tree); a(c.jump); a.ref(c.ob);
        a(c.x); a(c.z); a(c.dx); a(c.dz); a(c.D); a(c.radius); a(c.exit); a(c.yaw); a(c.startYaw); a(c.stand); a(c.rushing);
        auto stage = int(c.stage); a(stage); c.stage = Stage(stage);
        a(c.elapsed); a(c.d); a(c.bodyLift); a(c.direction);
        auto lanes = int(c.lanes.size()); a(lanes); c.lanes.resize(size_t(std::max(0, std::min(lanes, 16))));
        for (auto& l : c.lanes) {
            a(l.front); a(l.side); a(l.off);
            auto n = int(l.stops.size()); a(n); l.stops.resize(size_t(std::max(0, std::min(n, 64))));
            for (auto& d : l.stops) a(d);
        }
        a(c.load); a(c.start); a(c.end); a(c.origin); a(c.height); a(c.duration); a(c.speed); a(c.phase); a(c.t); a(c.weight); a(c.lift);
        a(c.hasFlex);
        auto& f = c.flex;
        a(f.x); a(f.y); a(f.z); a(f.dx); a(f.dz); a(f.width); a(f.h); a(f.bend); a(f.turn); a(f.settle); a(f.threshold); a(f.time);
        a(f.initial); a(f.cracked); a(f.down); a(f.done); a.ref(f.tree); a.ref(f.stump); a.ref(f.log);
        a(c.startX); a(c.startZ); a(c.base); a(c.climbHeight); a(c.grip); a(c.bark); a(c.rise); a(c.progress);
        a(c.release.x); a(c.release.y); a(c.release.z); a(c.release.angle); a(c.dropTime); a(c.fall); a(c.landed);
    }
    by(a);
}
}  // namespace

std::vector<double> Controller::save() const {
    Out o;
    Pose p = this->p; Climb c = this->p.climb;
    auto self = *this;
    fields(o, p, c, [&](Out& a) {
        a.ref(self.lastTree_); a(self.retreat_); a(self.stalled_); a.ref(self.lastContact_); a(self.contactTime_); a(self.cooldown_);
        a(self.scanAt_); a(self.impulseX_); a(self.impulseZ_); a(self.hasBypass_);
        if (self.hasBypass_) {
            const auto& b = self.bypass_;
            a(b.heading); a(b.sign); a(int(b.waypoints.size()));
            for (const auto& w : b.waypoints) { a(w.x); a(w.z); }
            a.ref(b.block); a(b.escape); a(b.check); a(b.x); a(b.z);
        }
    });
    return std::move(o.v);
}

bool Controller::load(World& world, const std::vector<double>& data) {
    In in{world, data};
    Controller next = *this;
    Pose& p = next.p; Climb c;
    fields(in, p, c, [&](In& a) {
        a.ref(next.lastTree_); a(next.retreat_); a(next.stalled_); a.ref(next.lastContact_); a(next.contactTime_); a(next.cooldown_);
        a(next.scanAt_); a(next.impulseX_); a(next.impulseZ_); a(next.hasBypass_);
        if (next.hasBypass_) {
            auto& b = next.bypass_;
            a(b.heading); a(b.sign);
            int n = 0; a(n); b.waypoints.resize(size_t(std::max(0, std::min(n, 4096))));
            for (auto& w : b.waypoints) { a(w.x); a(w.z); }
            a.ref(b.block); a(b.escape); a(b.check); a(b.x); a(b.z);
        }
    });
    if (!in.ok || in.i != data.size()) return false;
    p.climb = p.hasClimb ? std::move(c) : Climb{};
    *this = std::move(next);
    return true;
}

void Controller::step(World& world, double dt, const Input& input) {
    const int n = max(1, int(std::ceil(dt * 90)));
    for (int j = 0; j < n; j++) tick(world, dt / n, input);
}

void Controller::tick(World& world, double dt, const Input& input) {
    p.clock += dt; p.land = max(0.0, p.land - dt);
    p.assist = 0;
    if (p.working || p.signal) {
        p.speed = p.turn = p.steer = p.drive = retreat_ = impulseX_ = impulseZ_ = 0;
        p.run = p.impact = p.recoil = stalled_ = 0; hasBypass_ = false; scanAt_ = 0;
        p.gait = damp(p.gait, p.aligning ? .57 : 0, 13, dt);
        p.y = world.footing(p.x, p.z);
        return;
    }
    if (p.hasClimb) {
        advanceRoute(world, p, dt, input);
        const Climb& a = p.climb;
        if (!p.hasClimb && a.tree) {
            lastTree_ = a.hasFlex && a.flex.stump ? a.flex.stump : a.ob;
            // Pick a clear side of the trunk to resume travel after backing down.
            retreat_ = 0;
            for (double delta : {.98, -.98, 1.35, -1.35}) {
                const double yaw = p.yaw + delta;
                if (!overlaps(world, p.x + .86 * cos(yaw), p.z - .86 * sin(yaw), yaw)) { retreat_ = delta; break; }
            }
        }
        return;
    }
    if (lastTree_ && (distance(*lastTree_, p.x, p.z) > 2.22 || input.forward <= 0)) lastTree_ = nullptr;
    if (!lastTree_ || abs(input.turn) > .1) retreat_ = 0;
    if (retreat_ != 0) {
        const double amount = clamp(retreat_, -dt * 2.7, dt * 2.7);
        if (!overlaps(world, p.x, p.z, p.yaw + amount)) p.yaw += amount;
        retreat_ -= amount;
        if (abs(retreat_) < .001) retreat_ = 0;
        return;
    }
    const bool manual = abs(input.turn) > .12 || input.aim;
    const int sign = jsSign(input.forward);
    if (abs(input.forward) < .12) stalled_ = 0;
    if ((manual && (!(hasBypass_ && bypass_.escape) || abs(input.turn) > .48)) || abs(input.forward) < .12 ||
        (hasBypass_ && sign != bypass_.sign)) {
        hasBypass_ = false; scanAt_ = 0;
    }
    if (!hasBypass_ && input.forward > .14 && !manual && abs(p.turn) < .65) {
        Climb r;
        if (findRoute(world, p, input.run, r) && r.ob != lastTree_) {
            startRoute(world, p, r, input);
            impulseX_ = impulseZ_ = 0;
            return;
        }
    }
    cooldown_ -= dt; contactTime_ -= dt;
    p.impact = max(0.0, p.impact - dt * 1.34);
    const double strength = p.impact;
    p.recoil = p.force * sin((1 - strength) * kPi * 1.21) * strength * 1.8;
    if (!manual && abs(input.forward) >= .12 && !hasBypass_ && p.clock >= scanAt_) {
        const Block* block = blocker(world, p, sign, input.run);
        if (block) hasBypass_ = detour(world, p, p.yaw, sign, block, false, false, bypass_);
        scanAt_ = p.clock + (block ? .22 : input.run ? .025 : .055);
    }
    const double px = p.x, pz = p.z, oldYaw = p.yaw;
    double desired = input.forward * (sign < 0 ? .93 : input.run ? 4.85 - .54 * p.oldAge : 1.13);
    if (world.flooded(px, pz)) desired *= .46;
    else if (world.footing(px, pz) < kWater && bankDistance(px, pz) < .55) desired *= .62 * (1 + .08 * p.swimming);
    const double turnRate = input.run ? 2.54 : mix(3.92, 3.04, min(1.0, abs(p.speed)));
    p.turn = damp(p.turn, input.turn * turnRate, manual ? 17 : 25, dt);
    double yaw = oldYaw + p.turn * dt, driveYaw = yaw;
    if (hasBypass_) {
        Bypass& a = bypass_;
        auto& path = a.waypoints;
        auto gap = [&](const Waypoint& q) { return hypot(q.x - px, q.z - pz); };
        const double reach = .19 + .059 * abs(p.speed);
        while (!path.empty() && gap(path.front()) < reach) path.erase(path.begin());
        if (!path.empty()) {
            const Waypoint q = path.front();
            driveYaw = std::atan2(sign * (pz - q.z), sign * (q.x - px));
            const double bend = angleGap(driveYaw, a.heading);
            const double target = a.heading + clamp(bend, -1.02, 1.02);
            // Back or side-step out of a pocket before swinging the shoulders round.
            yaw = a.escape ? oldYaw : oldYaw + clamp(angleGap(target, oldYaw), -3.5 * dt, 3.5 * dt);
            desired *= 1 - .47 * smooth(.28, 1.57, abs(bend));
        } else {
            driveYaw = a.heading;
            yaw = oldYaw + clamp(angleGap(a.heading, oldYaw), -3.5 * dt, 3.5 * dt);
            if (abs(angleGap(a.heading, yaw)) < .001) { hasBypass_ = false; scanAt_ = 0; }
        }
        if (hasBypass_ && a.check <= p.clock) {
            if (hypot(a.x - px, a.z - pz) < .12 * abs(input.forward)) {
                Bypass next;
                const double heading = a.heading; const Block* blk = a.block;
                hasBypass_ = detour(world, p, heading, sign, blk, false, true, next);
                if (hasBypass_) bypass_ = std::move(next);
                scanAt_ = 0;
            } else {
                a.x = px; a.z = pz; a.check = p.clock + .52;
            }
        }
    }
    p.speed = damp(p.speed, desired, abs(desired) > .05 ? (hasBypass_ ? 10 : 6.8) : 14, dt);
    const double dx = (cos(driveYaw) * p.speed + impulseX_) * dt, dz = (-sin(driveYaw) * p.speed + impulseZ_) * dt;
    impulseX_ *= exp(-12 * dt); impulseZ_ *= exp(-12 * dt);
    double x = px + dx, z = pz + dz;
    bool hasContact = false; Hit contact;
    // Don't pin the shoulders against a wall while turning into a narrow gap.
    if (hasBypass_ && overlaps(world, x, z, yaw)) {
        const double straight = oldYaw + clamp(angleGap(bypass_.heading, oldYaw), -3.5 * dt, 3.5 * dt);
        if (!overlaps(world, x, z, straight)) yaw = straight;
        else if (!overlaps(world, x, z, oldYaw)) yaw = oldYaw;
    }
    for (int i = 0; i < 7; i++) {
        Hit h;
        if (!overlapImpl(world, x, z, yaw, nullptr, &h)) break;
        if (!hasContact) { hasContact = true; contact = h; }
        x += h.nx * (h.depth + .00001); z += h.nz * (h.depth + .00001);
    }
    if (overlaps(world, x, z, yaw)) {
        // In a narrow passage rotation can fail while forward travel still fits.
        if (!overlaps(world, px + dx, pz + dz, oldYaw)) { x = px + dx; z = pz + dz; yaw = oldYaw; }
        else {
            x = px; z = pz;
            if (overlaps(world, x, z, yaw)) yaw = oldYaw;
        }
    }
    if (hasBypass_) p.assist = angleGap(yaw, bypass_.heading);
    if (hasContact) {
        const Block* block = contact.block;
        const double nx = contact.nx, nz = contact.nz, f = contact.f;
        const double approach = max(0.0, -(dx * nx + dz * nz) / dt);
        if (!hasBypass_ && cooldown_ <= 0 && (lastContact_ != block || contactTime_ <= 0) && approach > .38) {
            p.kind = block->kind; p.hit = true; p.hitCount++;
            p.side = (nx * sin(yaw) + nz * cos(yaw)) >= 0 ? 1 : -1;
            p.front = f >= 0 ? 1 : -1;
            p.force = clamp(.39 + .32 * approach + .08 * abs(p.turn), .42, 1.13);
            p.impact = 1; cooldown_ = .84;
            impulseX_ = nx * p.force * .76; impulseZ_ = nz * p.force * .76;
            p.hitX = x + cos(yaw) * f - nx * .34; p.hitZ = z - sin(yaw) * f - nz * .34;
            p.hitY = world.ground(p.hitX, p.hitZ) + min(.94, block->h * .73);
        }
        lastContact_ = block; contactTime_ = .6;
        if (!hasBypass_ && approach > abs(p.speed) * .71) p.speed *= .46;
    }
    p.x = x; p.z = z; p.yaw = yaw;
    const double dist = hypot(x - px, z - pz), yawDelta = yaw - oldYaw;
    // Replan on actual obstruction even if a small steering input cancelled
    // the predictive path. A deliberate hard turn still has priority.
    if (hasContact && abs(input.forward) >= .12 && abs(input.turn) <= .48 && dist < dt * .24 * abs(input.forward)) {
        stalled_ += dt;
        if (stalled_ > .32) {
            const double heading = hasBypass_ ? bypass_.heading : yaw;
            Bypass next;
            hasBypass_ = detour(world, p, heading, sign, contact.block, false, true, next);
            if (hasBypass_) bypass_ = std::move(next);
            stalled_ = 0; scanAt_ = p.clock + .28;
            impulseX_ = impulseZ_ = 0;
        }
    } else stalled_ = max(0.0, stalled_ - dt * 2);
    const double step = dist + abs(yawDelta) * .395;
    p.travel += dist;
    p.run = damp(p.run, smooth(1.34, 3.97, dist / dt), 10, dt);
    p.stride = mix(1.247, 2.19, p.run);
    p.phase += step / p.stride;
    p.drive = damp(p.drive, clamp(((x - px) * cos(yaw) - (z - pz) * sin(yaw)) / (step != 0 ? step : 1), -1, 1), 12, dt);
    p.steer = damp(p.steer, clamp(yawDelta * .395 / (step != 0 ? step : 1), -1, 1), 11, dt);
    p.gait = damp(p.gait, smooth(.01, .5, step / dt), 12, dt);
    p.y = damp(p.y, world.footing(x, z), 17, dt);
}

}  // namespace taiga::bear
