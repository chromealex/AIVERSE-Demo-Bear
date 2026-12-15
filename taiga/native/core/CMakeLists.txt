# taiga_core: the shared world (World.cpp, port of tools/aiverse/reference/world.js), the bear controller (Bear.cpp) and the module.
# Other Тайга modules include TaigaWorld.h and call into these objects (all modules link into one host).
aiverse_native_module(ID taiga_core VERSION 1 ENTRY createTaigaCore SOURCES TaigaCore.cpp World.cpp Bear.cpp)
