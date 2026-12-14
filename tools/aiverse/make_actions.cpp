// Writes taiga/input/actions.json: the engine's RTS / top-down InputFlow scheme (enhanced_presets::unitsReference)
// with the original game's controls. A project asset replaces the defaults completely, so it starts from the full
// reference and changes only the top-down context:
//   - TopDownFire (read by taiga_core as "run") on Shift instead of Space / right mouse (main.js: ShiftLeft/Right);
//   - TopDownOrbitHold on the right mouse button: dragging orbits the camera around the bear (main.js drag);
//   - the game's keys of main.js `actions` as Taiga* actions (game.json topDown.moduleActions sends them to
//     taiga_core, which raises the mailbox variables taiga_key_* for the module that owns the action). F and X leave
//     TopDownEnter / TopDownWeaponNext (Enter and Tab keep them).
// Build and run against the engine checkout (third_party/aiverse or $AIVERSE_ROOT):
//   g++ -std=c++20 -I "$AIVERSE_ROOT" tools/aiverse/make_actions.cpp "$AIVERSE_ROOT/engine/data/Json.cpp" "$AIVERSE_ROOT/engine/core/Fixed.cpp" -o "$BUILD_ROOT/make_actions"
//   "$BUILD_ROOT/make_actions" > taiga/input/actions.json
#include "engine/platform/EnhancedInputConfig.h"
#include "engine/platform/EnhancedInputPresets.h"
#include <cstdio>

using namespace aiverse;
namespace ei = aiverse::lib::gameplay::inputflow;

int main() {
    auto asset = platform::enhanced_presets::unitsReference();
    // keep in step with kKeys in taiga/native/core/TaigaWorld.h and topDown.moduleActions in taiga/game.json
    const std::pair<const char*, platform::Key> keys[] = {
        {"TaigaSwat", platform::Key::E}, {"TaigaInteract", platform::Key::F}, {"TaigaCall", platform::Key::H},
        {"TaigaBuild", platform::Key::B}, {"TaigaLabor", platform::Key::G}, {"TaigaPlan", platform::Key::V},
        {"TaigaTown", platform::Key::M}, {"TaigaJournal", platform::Key::J}, {"TaigaExpeditions", platform::Key::X},
        {"TaigaTrack", platform::Key::N}};
    for (const auto& [name, key] : keys) asset.actions.push_back({name, ei::ValueType::Boolean});
    for (auto& c : asset.contexts) {
        if (c.context.name != "Units.DirectControl") continue;
        std::erase_if(c.context.mappings, [](const ei::Mapping& m) {
            return m.control.device == ei::Device::Keyboard &&
                   ((m.action == "TopDownEnter" && m.control.code == int(platform::Key::F)) ||
                    (m.action == "TopDownWeaponNext" && m.control.code == int(platform::Key::X)));
        });
        uint64_t id = 0;
        for (const auto& m : c.context.mappings) id = std::max(id, m.id);
        for (const auto& [name, key] : keys) {
            c.context.bind(name, {ei::Device::Keyboard, int(key)}, {}, {ei::Trigger::pressed()}, true);
            c.context.mappings.back().id = ++id;
        }
        for (auto& m : c.context.mappings) {
            if (m.action == "TopDownFire" && m.control.device == ei::Device::Keyboard) m.control.code = int(platform::Key::LeftShift);
            else if (m.action == "TopDownFire" && m.control.device == ei::Device::MouseButton) {
                m.control = {ei::Device::Keyboard, int(platform::Key::RightShift)};
            } else if (m.action == "TopDownOrbitHold") m.control = {ei::Device::MouseButton, 1};
        }
    }
    std::string err;
    platform::enhanced_config::Asset check;
    const Json out = platform::enhanced_config::writeAsset(asset);
    if (!platform::enhanced_config::readAsset(out, check, &err)) { std::fprintf(stderr, "invalid asset: %s\n", err.c_str()); return 1; }
    std::printf("%s\n", out.dump(2).c_str());
    return 0;
}
