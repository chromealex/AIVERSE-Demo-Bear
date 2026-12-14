// Variables shared by the Тайга native modules (stage 3). The modules talk through GameCore trigger variables
// (game.state(sim).trig.vars): deterministic, saved with the match, readable by HUD documents as {var:NAME}.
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
inline constexpr const char* kOutlook = "taiga_outlook";      // (stage 3) year outlook: 0 quiet, 1 poor harvest, 2 herd migration, 3 drought, 4 early frost
inline constexpr const char* kFish = "taiga_fish";            // salmon caught (total)
inline constexpr const char* kShelter = "taiga_shelter";      // 1 under a shelter roof (wolf bites x0.3)
inline constexpr const char* kLost = "taiga_lost";            // 1 after the bear starved
// Game keys raised by taiga_core (1 on press); taiga_family owns these three and resets them to 0.
inline constexpr const char* kKeyInteract = "taiga_key_interact";   // F
inline constexpr const char* kKeySwat = "taiga_key_swat";           // E
inline constexpr const char* kKeyCall = "taiga_key_call";           // H
inline constexpr const char* kMeal = "taiga_meal";            // seconds of the meal still running (wildlife.js state.meal): no new catch

// Mailboxes written by stage 3, consumed (added, then reset to 0) by the survival module.
inline constexpr const char* kFoodAdd = "taiga_food_add";     // satiety gained from game this tick
inline constexpr const char* kFoodLoss = "taiga_food_loss";   // satiety lost to wolf bites this tick

// Written by stage 3 (also kOutlook: the yearly draw lives in nature()).
inline constexpr const char* kGame = "taiga_game";            // hares and deer caught (total)
inline constexpr const char* kHunting = "taiga_hunting";      // 1 while the bear is in a catch (other actions wait)
inline constexpr const char* kGesture = "taiga_gesture";      // 1 while the bear roars, swats, marks or greets (dynasty.js p.signal)
inline constexpr const char* kCare = "taiga_cubs_care";       // cubs' care 0..100 (0 when there are no cubs)
inline constexpr const char* kGeneration = "taiga_generation";
inline constexpr const char* kWinters = "taiga_winters";      // winters of the current hero
inline constexpr const char* kAlert = "taiga_alert";          // 0 none, 1 lone wolf, 2 rival bear, 3 wolf pack
inline constexpr const char* kBearSize = "taiga_bear_size";   // body scale of the hero (cub 0.64 .. elder 1.1)
// Nature incidents (events.js nature(): owned by stage 3 because the schedule follows the family's life).
inline constexpr const char* kIncident = "taiga_incident";    // 0 none, 1 flood, 2 fire, 3 wolf pack, 4 salmon run
inline constexpr const char* kIncidentT = "taiga_incident_t"; // seconds since the incident began
inline constexpr const char* kIncidentLeft = "taiga_incident_left";
inline constexpr const char* kWinter = "taiga_winter";        // stage 2: 1 in the winter season
inline constexpr const char* kFireX = "taiga_fire_x";         // forest fire centre (map metres) and radius while kIncident == 2
inline constexpr const char* kFireZ = "taiga_fire_z";
inline constexpr const char* kFireR = "taiga_fire_r";
inline constexpr const char* kYield = "taiga_yield";          // multiplier of food from game (marked land, drought, sharing with cubs)
inline constexpr const char* kSharing = "taiga_sharing";      // 1 while the bear feeds cubs (hunts even when full)
inline constexpr const char* kMarks = "taiga_marks";          // tree marks made (cumulative)
inline constexpr const char* kGrown = "taiga_grown";          // 1 once the litter is grown: the "heir" command is available
inline constexpr const char* kWarningT = "taiga_warning_t";   // seconds until the next wolf springs (0: none), for the HUD
inline constexpr const char* kWarningCub = "taiga_warning_cub";   // 1 when that wolf goes for a cub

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
// written by taiga_family for stage 2 (dynasty.js conditions())
inline constexpr const char* kInsulation = "taiga_insulation";   // stage 4: subtracted from the hibernation cost
inline constexpr const char* kSleepCost = "taiga_sleep_cost";   // s.sleepCost before insulation: 18 + min(winters, 10) + 10 in an early frost
inline constexpr const char* kDrain = "taiga_drain";            // s.drain factor without resting: 1 + .035 min(winters, 10) + .35 drought + .65 winter frost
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
// Written by stage 3 (wildlife.js state.scent): nearest prey within 15 + 4 * scent skill metres.
inline constexpr const char* kScent = "taiga_scent";          // 1 while something is scented
inline constexpr const char* kScentX = "taiga_scent_x";
inline constexpr const char* kScentZ = "taiga_scent_z";
inline constexpr const char* kScentKind = "taiga_scent_kind"; // 1 hare, 2 deer, 3 fish
// Bear climbing (world.js p.climb), written by whoever moves the bear on obstacles: 0 none, 1 tree, 2 rock / log, 3 jump.
inline constexpr const char* kClimb = "taiga_climb";
inline constexpr const char* kClimbX = "taiga_climb_x";       // trunk centre (map metres) and radius while on a tree
inline constexpr const char* kClimbZ = "taiga_climb_z";
inline constexpr const char* kClimbR = "taiga_climb_r";
inline constexpr const char* kClimbRise = "taiga_climb_rise"; // metres above the start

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
