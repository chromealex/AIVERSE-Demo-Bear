# Game C++ of Тайга (docs/native-modules.md of the engine). One native module per area, each in its own folder:
#   core/     taiga_core: world frame (original world metres <-> map cells), the bear entity, shared HUD vars (stage 1)
#   survival/ taiga_survival: seasons, satiety, hibernation, the den, river ice and salmon (stage 2)
#   wildlife/ taiga_wildlife: hares, deer herd, the bear's catch (stage 3)
#   family/   taiga_family: lineage, cubs, partner, wolves and fights, nature incidents (stage 3)
#   construction/ taiga_construction: build queue, stock, caches, supply nodes (stage 4)
#   journeys/ taiga_journeys: skills, expeditions and their journal (stage 4)
# Later stages add a folder here (add_subdirectory) and an entry in rules.json "nativeModules"; they do not edit core/.
add_subdirectory(core)
add_subdirectory(survival)
add_subdirectory(wildlife)
add_subdirectory(family)
add_subdirectory(construction)
add_subdirectory(journeys)

# Headless smoke of stage 2 on the real project (taiga/native/tests/Stage2Check.cpp). Off by default; enable with
# -DTAIGA_STAGE2_CHECK=ON on a desktop build, then run: taiga_stage2_check <path to taiga/>.
option(TAIGA_STAGE2_CHECK "Build the stage 2 headless smoke" OFF)
if(TAIGA_STAGE2_CHECK AND NOT EMSCRIPTEN)
    add_executable(taiga_stage2_check tests/Stage2Check.cpp)
    target_link_libraries(taiga_stage2_check PRIVATE aiverse_game)
endif()

# Headless checks of stage 3 on the real project (taiga/native/tests/Stage3Check.cpp). Off by default; enable with
# -DTAIGA_STAGE3_CHECK=ON on a desktop build, then run: taiga_stage3_check <path to taiga/>.
option(TAIGA_STAGE3_CHECK "Build the stage 3 headless checks" OFF)
if(TAIGA_STAGE3_CHECK AND NOT EMSCRIPTEN)
    add_executable(taiga_stage3_check tests/Stage3Check.cpp)
    target_link_libraries(taiga_stage3_check PRIVATE aiverse_game)
endif()

# Match test of stage 4 on the real engine (desktop only): taiga_stage4_match <taiga dir>
if(NOT EMSCRIPTEN AND NOT ANDROID AND NOT IOS)
    add_executable(taiga_stage4_match tests/Stage4Match.cpp)
    target_link_libraries(taiga_stage4_match PRIVATE aiverse_game)
    target_include_directories(taiga_stage4_match PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_SOURCE_DIR}/libraries/include")
endif()
