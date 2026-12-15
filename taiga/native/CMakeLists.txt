# Game C++ of Тайга (docs/native-modules.md of the engine). One native module per area, each in its own folder:
#   core/     taiga_core: world frame (original world metres <-> map cells), the bear entity, shared HUD vars (stage 1)
# Later stages add a folder here (add_subdirectory) and an entry in rules.json "nativeModules"; they do not edit core/.
add_subdirectory(core)
