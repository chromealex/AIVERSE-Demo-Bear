// Trigger variables shared by the Тайга native modules: GameState::trig.vars (GameCore::setVar). Deterministic,
// saved with the match and visible to HUD documents as {var:NAME}. Every variable has one writer; mailboxes are
// written by any module and consumed (reset to 0) by their owner every tick. Positions are map metres (the
// Transform frame), never original world metres.
#pragma once
#include "engine/game/GameCore.h"
#include <string>

namespace taiga::bus {

// ---- written every tick by taiga_survival (stage 2)
inline constexpr const char* kFood = "taiga_food";          // satiety 0..100
inline constexpr const char* kSeason = "taiga_season";      // 0 autumn, 1 winter, 2 spring, 3 summer (seasons.js cal.index)
inline constexpr const char* kYear = "taiga_year";          // cal.years: winters slept through
inline constexpr const char* kSleeping = "taiga_sleeping";  // 0/1: hibernation in progress
inline constexpr const char* kWinter = "taiga_winter";      // 0/1
inline constexpr const char* kFish = "taiga_fish";          // salmon caught in total
inline constexpr const char* kFishNear = "taiga_fish_near";       // 0/1: a visible salmon within 31 m (JS scent rule)
inline constexpr const char* kFishNearX = "taiga_fish_near_x";    // the nearest one, map metres
inline constexpr const char* kFishNearZ = "taiga_fish_near_z";
inline constexpr const char* kPlanning = "taiga_planning";       // stage 4: 1 while the planning panel is open (= taiga::kVarPlanning)
inline constexpr const char* kModal = "taiga_modal";             // stage 4 view: 0 none, 1 field book, 2 camp overview (bear keys ignored)
inline constexpr const char* kFishFood = "taiga_fish_food";       // % satiety a salmon gives now (26, 34 in a salmon run)
// salmon caught by taiga_wildlife's hunt (stage 3). Salmon are rules units of type "salmon"; a hidden one is
// killed (hp 0), so a catchable salmon is alive with hp > 0.
inline constexpr const char* kFishHunt = "taiga_fish_hunt";       // stage 3: packed id + 1 of the salmon held (0 none); survival leaves it alone
inline constexpr const char* kFishCaught = "taiga_fish_caught";   // mailbox, stage 3 writes packed id + 1 at the bite, survival counts and resets
inline constexpr const char* kSurge = "taiga_surge";              // flood surge of the water level, metres
inline constexpr const char* kFlooded = "taiga_flooded";          // 0/1: the bear stands on a flooded bank
inline constexpr const char* kShelter = "taiga_shelter";    // 0/1: the bear is at its finished den (bites x0.3)
inline constexpr const char* kStarted = "taiga_started";    // 0/1: the bear has moved, the calendar runs
inline constexpr const char* kLost = "taiga_lost";          // 0 playing, 1 starved, 2 winter came without a den
inline constexpr const char* kCold = "taiga_cold";                 // frost 0..1 driving the river ice (seasons.js frost.y, world.setFrost)
inline constexpr const char* kSnow = "taiga_snow";                 // ground snow pack 0..1 (weather.snowpack)
inline constexpr const char* kSnowfall = "taiga_snowfall";         // falling snow density 0..1 (frost.x)
inline constexpr const char* kDenActivity = "taiga_den_activity";  // 0 none, 1 digging, 2 lining (camp.activity())
inline constexpr const char* kDenProgress = "taiga_den_progress";  // progress of that activity 0..1
inline constexpr const char* kMeal = "taiga_meal";                 // seconds of the current meal left (JS state.meal); no new catch while > 0
inline constexpr const char* kFoodOverflow = "taiga_food_overflow";  // cumulative satiety eaten above 100 (JS s.overflow)
inline constexpr const char* kDen = "taiga_den";            // 0/1: a den site is placed
inline constexpr const char* kDenX = "taiga_den_x";         // the burrow, map metres (Transform frame)
inline constexpr const char* kDenZ = "taiga_den_z";
inline constexpr const char* kDenYaw = "taiga_den_yaw";     // turns [0, 1), engine Transform convention
inline constexpr const char* kDenReady = "taiga_den_ready"; // 0/1: dug and lined (cal.home)
// mailboxes consumed by taiga_survival
inline constexpr const char* kFoodAdd = "taiga_food_add";   // satiety to add (game caught, already scaled); clamped to 100
inline constexpr const char* kFoodLoss = "taiga_food_loss"; // satiety to remove (wolf bites, fire)

// ---- written by the wildlife / family module (stage 3)
inline constexpr const char* kGame = "taiga_game";          // hares and deer caught in total
inline constexpr const char* kHunting = "taiga_hunting";    // 0/1: a hunt animation holds the bear
inline constexpr const char* kCubsCare = "taiga_cubs_care";
inline constexpr const char* kGeneration = "taiga_generation";
inline constexpr const char* kWinters = "taiga_winters";
inline constexpr const char* kAlert = "taiga_alert";        // 0 none, 1 lone wolf, 2 rival, 3 pack
inline constexpr const char* kBearSize = "taiga_bear_size";
inline constexpr const char* kOutlook = "taiga_outlook";    // 0 quiet, 1 poor harvest, 2 herd migration, 3 drought, 4 early frost
inline constexpr const char* kIncident = "taiga_incident";  // Incident below
inline constexpr const char* kIncidentTime = "taiga_incident_t";     // seconds since the incident began
inline constexpr const char* kIncidentLeft = "taiga_incident_left";  // seconds until it ends
inline constexpr const char* kFireX = "taiga_fire_x";       // fire centre, map metres (while incident 2)
inline constexpr const char* kFireZ = "taiga_fire_z";
inline constexpr const char* kFireR = "taiga_fire_r";       // fire radius, metres
inline constexpr const char* kYield = "taiga_yield";        // multiplier for game food
inline constexpr const char* kSharing = "taiga_sharing";    // 0/1: the bear feeds cubs and hunts even when full
inline constexpr const char* kMarks = "taiga_marks";        // tree marks, cumulative
inline constexpr const char* kGrown = "taiga_grown";        // 0/1: the litter is grown, heir choice available
inline constexpr const char* kWarningTime = "taiga_warning_t";    // seconds to the next wolf spring (HUD)
inline constexpr const char* kWarningCub = "taiga_warning_cub";   // 0/1: that spring targets a cub

// ---- written by the construction / journeys module (stage 4), read by taiga_survival
inline constexpr const char* kInsulation = "taiga_insulation";   // subtracted from the hibernation cost
inline constexpr const char* kDenHelp = "taiga_den_help";          // family helpers at the den (camp.help, .52 each, x.46 for a young cub), every tick
inline constexpr const char* kResting = "taiga_resting";         // 0/1: halves the satiety drain
inline constexpr const char* kSleepCost = "taiga_sleep_cost";      // hibernation cost in % before insulation (stage 3, dynasty.js s.sleepCost)
inline constexpr const char* kDrain = "taiga_drain";               // satiety drain factor (stage 3, dynasty.js s.drain; resting halves it here)
// the bear's den-work pose (seasons.js p.dig / p.rake / p.noseDown), every tick; the bear view (stage 1) animates it
inline constexpr const char* kBearDig = "taiga_bear_dig";          // 0..1 paw stroke amplitude
inline constexpr const char* kBearRake = "taiga_bear_rake";        // stroke phase, radians [0, 2 pi)
inline constexpr const char* kBearNose = "taiga_bear_nose";        // 0..1 head lowered
inline constexpr const char* kSheltered = "taiga_sheltered";     // 0/1: under a built shelter (JS s.protected)
inline constexpr const char* kSkillStamina = "taiga_skill_stamina";    // skill levels 0..5
inline constexpr const char* kSkillSwimming = "taiga_skill_swimming";
inline constexpr const char* kSkillStrength = "taiga_skill_strength";
inline constexpr const char* kSkillScent = "taiga_skill_scent";
inline constexpr const char* kSkillHunting = "taiga_skill_hunting";
inline constexpr const char* kVillage = "taiga_village";         // 0/1: founded at the first build (JS village.found)
inline constexpr const char* kVillageX = "taiga_village_x";      // map metres (Transform frame)
inline constexpr const char* kVillageZ = "taiga_village_z";
inline constexpr const char* kTrip = "taiga_trip";               // 0 none, 1 falls, 2 marsh, 3 stag, 4 ice (taiga_journeys)

enum Incident { kIncidentNone = 0, kIncidentFlood = 1, kIncidentFire = 2, kIncidentPack = 3, kIncidentSalmon = 4 };

// ---- helpers over game.state(sim).trig.vars (a missing variable reads as 0)
inline aiverse::Real get(aiverse::game::GameCore& game, aiverse::Simulation& sim, const char* name) {
    const auto& vars = game.state(sim).trig.vars;
    const auto it = vars.find(name);
    return it == vars.end() ? aiverse::Real{} : it->second;
}
inline bool flag(aiverse::game::GameCore& game, aiverse::Simulation& sim, const char* name) {
    return get(game, sim, name) != aiverse::Real{};
}
inline void set(aiverse::game::GameCore& game, aiverse::Simulation& sim, const char* name, aiverse::Real value) {
    game.setVar(sim, name, value);
}
inline void add(aiverse::game::GameCore& game, aiverse::Simulation& sim, const char* name, aiverse::Real value) {
    game.setVar(sim, name, get(game, sim, name) + value);
}
// Reads a mailbox and resets it to 0 (owner only).
inline aiverse::Real take(aiverse::game::GameCore& game, aiverse::Simulation& sim, const char* name) {
    const auto v = get(game, sim, name);
    if (v != aiverse::Real{}) game.setVar(sim, name, aiverse::Real{});
    return v;
}

}  // namespace taiga::bus
