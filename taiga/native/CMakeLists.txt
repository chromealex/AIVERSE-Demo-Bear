# Game C++ of Тайга (docs/native-modules.md of the engine). One native module per area, each in its own folder:
#   core/     taiga_core: world frame (original world metres <-> map cells), the bear entity, shared HUD vars (stage 1)
# Later stages add a folder here (add_subdirectory) and an entry in rules.json "nativeModules"; they do not edit core/.
add_subdirectory(core)
#   construction/  taiga_construction: build queue, stock, caches, supply nodes (stage 4)
#   journeys/      taiga_journeys: skills, expeditions and their journal (stage 4)
add_subdirectory(construction)
add_subdirectory(journeys)
# Match test of stage 4 on the real engine (desktop only): taiga_stage4_match <taiga dir>
if(NOT EMSCRIPTEN AND NOT ANDROID AND NOT IOS)
    add_executable(taiga_stage4_match tests/Stage4Match.cpp)
    target_link_libraries(taiga_stage4_match PRIVATE aiverse_game)
    target_include_directories(taiga_stage4_match PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_SOURCE_DIR}/libraries/include")
endif()
