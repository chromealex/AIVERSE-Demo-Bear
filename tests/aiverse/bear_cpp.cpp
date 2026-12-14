// C++ side of the controller parity check (see bear_js.mjs): same scripted input, same output columns.
#include "../../taiga/native/core/Bear.h"
#include <cstdio>
#include <cstdlib>
using namespace taiga;
static bear::Input inputAt(int frame) {
    const double t = frame / 60.0;
    const char* s = getenv("SEED"); const uint64_t seg = uint64_t(t / 2.5) + uint64_t(s ? atoi(s) : 0) * 1000;
    const uint32_t k = uint32_t(seg * 2654435761ull) % 997;
    const double forward[] = {1, 1, 1, .6, 1, -.7, 1, 0, 1, 1}, turn[] = {0, 0, .4, -.6, 0, 0, 1, -1, 0, .2};
    return {forward[k % 10], turn[(k >> 3) % 10], (k % 7) < 2, false};
}
int main(int argc, char** argv) {
    const int frames = argc > 1 ? atoi(argv[1]) : 3600;
    geo::World world;
    bear::Controller c;
    c.p.y = world.ground(0, 0);
    for (int f = 0; f < frames; f++) {
        c.step(world, 1 / 60.0, inputAt(f));
        const auto& p = c.p;
        const int climb = p.hasClimb ? (p.climb.tree ? 1 : p.climb.jump ? 3 : 2) : 0;
        printf("%.6f %.6f %.6f %.6f %.6f %d %d %d\n", p.x, p.z, p.y, p.yaw, p.tilt, climb, p.hitCount, p.snaps);
    }
}
