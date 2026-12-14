// taiga_core: stage 1 of the AIVERSE port. Keeps the world frame of the original game and the bear's entity in
// NativeState and publishes the bear's position in original world metres as HUD variables. Later stages build their
// own modules on top of TaigaWorld.h instead of growing this one.
#include "TaigaWorld.h"
#include "engine/sim/CommonComponents.h"
#include <memory>
#include <stdexcept>

namespace {
using namespace aiverse;
using namespace aiverse::game;

class TaigaCore final : public NativeModule {
public:
    void setup(GameCore& game, Simulation& sim, NativeState& state, const Json& config) const override {
        const std::string bear = config.getStr("bear", "bear");
        if (game.rules().findType(bear) < 0) throw std::runtime_error("native module 'taiga_core': unknown bear type '" + bear + "'");
        state.values["bearType"] = game.rules().findType(bear);
        state.values[taiga::kStateOriginX] = q16(config.getFx("originX", Real{}));
        state.values[taiga::kStateOriginZ] = q16(config.getFx("originZ", Real{}));
        state.values[taiga::kStateBear] = int64_t(kNullEntity.packed());
        (void)sim;
    }

    void tick(GameCore& game, Simulation& sim, NativeState& state) const override {
        auto& v = state.values;
        Entity bear = Entity::fromPacked(uint64_t(v.at(taiga::kStateBear)));
        if (bear == kNullEntity || !sim.world().alive(bear)) {
            const auto units = game.unitsOf(sim, 1, int(v.at("bearType")));
            bear = units.empty() ? kNullEntity : units.front();
            v[taiga::kStateBear] = int64_t(bear.packed());
        }
        if (bear == kNullEntity || sim.tick() % sim.tickRate() != 0) return;
        if (const auto* t = sim.world().tryGet<Transform>(bear)) {
            game.setVar(sim, taiga::kVarBearX, t->pos.x + fromQ16(v.at(taiga::kStateOriginX)));
            game.setVar(sim, taiga::kVarBearZ, t->pos.z + fromQ16(v.at(taiga::kStateOriginZ)));
        }
    }
};
}  // namespace

std::unique_ptr<aiverse::game::NativeModule> createTaigaCore() { return std::make_unique<TaigaCore>(); }
