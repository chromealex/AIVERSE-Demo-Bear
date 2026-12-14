// The trigger variables stage 3 still READS from stages 2 and 4 until their components are published (stage 1 rule:
// no trigger variables between modules). Stage 3's own state is in family/Components.h; the bear's hold flags and
// climb come from stage 1's core/Components.h; keys arrive as taiga_family's own command.
// Producers and consumers are listed per name; a mailbox is written by one module and reset to 0 by its consumer.
// Positions are map metres (the Transform frame). The same strings are listed by stage 2 in
// taiga/native/survival/TaigaBus.h; once both are merged, the modules include that one and this copy goes.
#pragma once
#include "engine/game/GameCore.h"
#include <string>

namespace taiga::bus {

// Written by the survival / seasons module (stage 2), read here. Season index: 0 autumn, 1 winter, 2 spring, 3 summer.
inline constexpr const char* kFood = "taiga_food";            // satiety 0..100
inline constexpr const char* kSeason = "taiga_season";        // calendar index (seasons.js cal.index)
inline constexpr const char* kYear = "taiga_year";            // calendar years (cal.years)
inline constexpr const char* kSleeping = "taiga_sleeping";    // 1 while the bear hibernates
inline constexpr const char* kStarted = "taiga_started";      // 1 once the bear has walked (s.started)
inline constexpr const char* kFish = "taiga_fish";            // salmon caught (total)
inline constexpr const char* kShelter = "taiga_shelter";      // 1 under a shelter roof (wolf bites x0.3)
inline constexpr const char* kLost = "taiga_lost";            // 1 after the bear starved
inline constexpr const char* kMeal = "taiga_meal";            // seconds of the meal still running (wildlife.js state.meal): no new catch

// Mailboxes written by stage 3, consumed (added, then reset to 0) by the survival module.
inline constexpr const char* kFoodAdd = "taiga_food_add";     // satiety gained from game this tick
inline constexpr const char* kFoodLoss = "taiga_food_loss";   // satiety lost to wolf bites this tick

inline constexpr const char* kWinter = "taiga_winter";        // stage 2: 1 in the winter season

// Written by stage 4 (construction, expeditions, skills), read here.
inline constexpr const char* kSkillStamina = "taiga_skill_stamina";    // skill levels 0..5
inline constexpr const char* kSkillSwimming = "taiga_skill_swimming";
inline constexpr const char* kSkillStrength = "taiga_skill_strength";  // +0.2 s of swat guard per level
inline constexpr const char* kSkillScent = "taiga_skill_scent";        // nose 15 + 4 per level metres
inline constexpr const char* kSkillHunting = "taiga_skill_hunting";    // catch cone +6% per level
inline constexpr const char* kSheltered = "taiga_sheltered";           // 1 under a shelter roof within 5 m (bites x0.3)
// den (stage 2, taiga_survival)
inline constexpr const char* kDen = "taiga_den";            // 0/1: a den site is placed
inline constexpr const char* kDenX = "taiga_den_x";         // the burrow, map metres
inline constexpr const char* kDenZ = "taiga_den_z";
inline constexpr const char* kDenReady = "taiga_den_ready"; // 0/1: dug and lined (cal.home)
inline constexpr const char* kInsulation = "taiga_insulation";   // stage 4: subtracted from the hibernation cost
inline constexpr const char* kVillage = "taiga_village";               // 1 once a settlement exists
inline constexpr const char* kVillageX = "taiga_village_x";            // its centre, map metres
inline constexpr const char* kVillageZ = "taiga_village_z";
// Village work (stage 4 village.js): worker i = 0 partner, 1..2 cubs. Task 0 none, 1 patrol, 2 forage, 3 rest,
// 4 carry to camp, 5 help at den, 6 help the bear, 7 build, 8 go to a node, 9 gather. _at written back here:
// 1 within 1.2 m of the target, 0 on the way, -1 absent (no partner yet, cub grown or gone).
inline std::string worker(int i, const char* field) { return "taiga_worker" + std::to_string(i) + field; }   // "_task", "_x", "_z", "_at"
// Hunting pressure (stage 4 journeys.js atlas.areas): count, then per area x / z (map metres), load x100, fish 0/1.
inline constexpr const char* kAreas = "taiga_areas";
inline std::string area(int i, const char* field) { return "taiga_area" + std::to_string(i) + field; }   // "_x", "_z", "_load", "_fish"

// Stage 2 (river): nearest visible salmon within 31 m, folded into the scent below.
// salmon catch (stage 2 owns the fish, stage 3 the catch): ids are Entity::packed() + 1 (0 = none)
inline constexpr const char* kFishFood = "taiga_fish_food";     // stage 2: satiety of a salmon (26, 34 in a run)
inline constexpr const char* kFishHunt = "taiga_fish_hunt";     // stage 3: the salmon held by the catch; back to 0 at the finish
inline constexpr const char* kFishCaught = "taiga_fish_caught"; // stage 3 mailbox at eat (.48 s): stage 2 counts it and resets to 0
inline constexpr const char* kTripFish = "taiga_trip_fish";     // stage 4: state.tripFish (fishing trip: catch even when full)
inline constexpr const char* kFishNear = "taiga_fish_near";
inline constexpr const char* kFishNearX = "taiga_fish_near_x";
inline constexpr const char* kFishNearZ = "taiga_fish_near_z";

inline aiverse::Real get(aiverse::game::GameCore& game, aiverse::Simulation& sim, const char* name) {
    const auto& vars = game.state(sim).trig.vars;
    const auto it = vars.find(name);
    return it == vars.end() ? aiverse::Real{} : it->second;
}
inline bool flag(aiverse::game::GameCore& game, aiverse::Simulation& sim, const char* name) {
    return get(game, sim, name) > aiverse::Real{};
}
inline aiverse::Real get(aiverse::game::GameCore& game, aiverse::Simulation& sim, const std::string& name) {
    return get(game, sim, name.c_str());
}
inline bool flag(aiverse::game::GameCore& game, aiverse::Simulation& sim, const std::string& name) {
    return get(game, sim, name.c_str()) > aiverse::Real{};
}
inline void add(aiverse::game::GameCore& game, aiverse::Simulation& sim, const char* name, aiverse::Real value) {
    game.setVar(sim, name, get(game, sim, name) + value);
}

}  // namespace taiga::bus
