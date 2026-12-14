// Stage 4's public camp state (taiga_construction), for the other modules. No trigger variables between modules
// (core/Components.h): each field has one writer, named below; positions are map metres (the Transform frame).
//   - CampEffect on the bear: what the camp does for it this tick (building.js effects);
//   - CampUi on the bear: the planning panel and the view's modal screen (they take the keys);
//   - Village on the "camp" entity: the family camp (village.js), which exists once the first build founded it; the
//     camp centre is that entity's Transform;
//   - CampTask on a family member's entity while it works for the camp (village.js crew): stage 3 puts it on the
//     member and writes slot / role / at, taiga_construction writes the task and its target. The member's position is
//     its Transform.
// Registered as persistent by taiga_construction's setup (registerCamp).
#pragma once
#include "engine/core/Archive.h"
#include "engine/core/Fixed.h"
#include "engine/sim/Simulation.h"

namespace taiga::stage4 {

// On the bear entity, written every tick by taiga_construction.
struct CampEffect {
    int32_t insulation = 0;     // subtracted from the hibernation cost (stage 2)
    bool resting = false;       // at a finished bed: halves the satiety drain
    bool sheltered = false;     // under a finished shelter (JS s.protected): bites x0.3
    aiverse::Real denHelp{};    // family helpers at the bear's den (camp.help: .52 each, x.46 for a young cub), stage 2 reads
    friend void io(aiverse::Archive& a, CampEffect& v) { a(v.insulation, v.resting, v.sheltered, v.denHelp); }
};

// On the bear entity, written every tick by taiga_construction: the screens that take the keys (main.js keydown).
// Stage 2 drops B while either is open.
struct CampUi {
    bool plan = false;          // the planning panel is open (construction.js)
    int32_t modal = 0;          // the view's modal screen: 0 none, 1 field book, 2 camp overview
    friend void io(aiverse::Archive& a, CampUi& v) { a(v.plan, v.modal); }
};

// On the "camp" entity (one, from the founding build on; its Transform is the camp centre), taiga_construction.
// Readers: World::eachExistingConst<Village> with the entity's Transform.
struct Village {
    bool enabled = true;        // the camp works (village.js toggle(): the overview pauses / resumes it)
    friend void io(aiverse::Archive& a, Village& v) { a(v.enabled); }
};

// On a family member's entity while it is on camp duty (village.js crew[slot]).
struct CampTask {
    // stage 3 (the member's owner)
    int32_t slot = -1;          // crew slot 0..2
    int32_t role = 0;           // > 0: the member can work (1 partner, 2 grown cub, 3 young cub)
    int32_t at = 0;             // -1 off duty, 0 on its way, 1 arrived at the target
    // taiga_construction
    int32_t task = 0;           // 0 none, else the village.js task id (go to x / z)
    aiverse::Real x{}, z{};     // target, map metres
    bool face = false;          // turn to (faceX, faceZ) once there
    aiverse::Real faceX{}, faceZ{};
    friend void io(aiverse::Archive& a, CampTask& v) { a(v.slot, v.role, v.at, v.task, v.x, v.z, v.face, v.faceX, v.faceZ); }
};

// CampTask may be registered first by taiga_family (it adds the component): each registers it only once.
inline void registerCamp(aiverse::Simulation& sim) {
    sim.registerPersistentComponent<CampEffect>("taiga.stage4.camp_effect", 1);
    sim.registerPersistentComponent<CampUi>("taiga.stage4.camp_ui", 1);
    aiverse::PersistentEcsRegistry::ComponentValue probe;
    if (!sim.persistentEcs().componentDefault("taiga.stage4.camp_task", probe))
        sim.registerPersistentComponent<CampTask>("taiga.stage4.camp_task", 1);
    sim.registerPersistentComponent<Village>("taiga.stage4.village", 1);
}

}  // namespace taiga::stage4
