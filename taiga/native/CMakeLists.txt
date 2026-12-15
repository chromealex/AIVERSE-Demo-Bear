# Game C++ of Тайга (docs/native-modules.md of the engine). One native module per area, each in its own folder:
#   core/     taiga_core: world frame (original world metres <-> map cells), the bear entity, shared HUD vars (stage 1)
#   survival/ taiga_survival: seasons, satiety, hibernation, the den, river ice and salmon (stage 2)
# Later stages add a folder here (add_subdirectory) and an entry in rules.json "nativeModules"; they do not edit core/.
add_subdirectory(core)
add_subdirectory(survival)

# Headless smoke of stage 2 on the real project (taiga/native/tests/Stage2Check.cpp). Off by default; enable with
# -DTAIGA_STAGE2_CHECK=ON on a desktop build, then run: taiga_stage2_check <path to taiga/>.
option(TAIGA_STAGE2_CHECK "Build the stage 2 headless smoke" OFF)
if(TAIGA_STAGE2_CHECK AND NOT EMSCRIPTEN)
    add_executable(taiga_stage2_check tests/Stage2Check.cpp)
    target_link_libraries(taiga_stage2_check PRIVATE aiverse_game)
endif()
