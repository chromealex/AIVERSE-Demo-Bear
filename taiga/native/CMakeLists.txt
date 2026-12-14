# Game C++ of Тайга (docs/native-modules.md of the engine). One native module per area, each in its own folder:
#   core/     taiga_core: world frame (original world metres <-> map cells), the bear entity, shared HUD vars (stage 1)
#   wildlife/ taiga_wildlife: hares, deer herd, the bear's catch (stage 3)
#   family/   taiga_family: lineage, cubs, partner, wolves and fights, nature incidents (stage 3)
# Later stages add a folder here (add_subdirectory) and an entry in rules.json "nativeModules"; they do not edit core/.
add_subdirectory(core)
add_subdirectory(wildlife)
add_subdirectory(family)

# Headless checks of stage 3 on the real project (taiga/native/tests/Stage3Check.cpp). Off by default; enable with
# -DTAIGA_STAGE3_CHECK=ON on a desktop build, then run: taiga_stage3_check <path to taiga/>.
option(TAIGA_STAGE3_CHECK "Build the stage 3 headless checks" OFF)
if(TAIGA_STAGE3_CHECK AND NOT EMSCRIPTEN)
    add_executable(taiga_stage3_check tests/Stage3Check.cpp)
    target_link_libraries(taiga_stage3_check PRIVATE aiverse_game)
endif()
