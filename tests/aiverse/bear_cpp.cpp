// C++ side of the controller parity check (see bear_js.mjs): same scripted input, same output columns.
#include "../../taiga/native/core/Bear.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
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
    auto world = std::make_unique<geo::World>();
    auto c = std::make_unique<bear::Controller>();
    c->p.y = world->ground(0, 0);
    // RESTORE_EVERY=n: every n frames save the controller, keep the stumps and fallen logs (in the game: entities)
    // and continue in fresh objects rebuilt from them (what a save / load does); the output must not change
    const char* re = getenv("RESTORE_EVERY");
    const int every = re ? atoi(re) : 0;
    for (int f = 0; f < frames; f++) {
        if (every > 0 && f > 0 && f % every == 0) {
            const auto state = c->save();
            auto w2 = std::make_unique<geo::World>();
            for (const auto& b : world->stumps()) w2->adoptStump(b);
            for (const auto& b : world->fallen()) w2->adoptFallen(b);
            auto c2 = std::make_unique<bear::Controller>();
            if (!c2->load(*w2, state)) { fprintf(stderr, "load failed at frame %d\n", f); return 1; }
            world = std::move(w2); c = std::move(c2);
        }
        c->step(*world, 1 / 60.0, inputAt(f));
        const auto& p = c->p;
        const int climb = p.hasClimb ? (p.climb.tree ? 1 : p.climb.jump ? 3 : 2) : 0;
        printf("%.6f %.6f %.6f %.6f %.6f %d %d %d\n", p.x, p.z, p.y, p.yaw, p.tilt, climb, p.hitCount, p.snaps);
    }
}
