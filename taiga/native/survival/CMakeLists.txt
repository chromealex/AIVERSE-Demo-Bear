# taiga_survival (stage 2): seasons on world-calendar, satiety on survival-ecology, the den, river ice and salmon.
aiverse_native_module(ID taiga_survival VERSION 1 ENTRY createTaigaSurvival SOURCES TaigaSurvival.cpp)
aiverse_native_use_libraries(aiverse_native_taiga_survival world-calendar survival-ecology)
# stage 1's shared world (TaigaWorld.h: geo::bankDistance, World::ground, setDen, setFrost) is compiled in taiga_core
target_link_libraries(aiverse_native_taiga_survival PRIVATE aiverse_native_taiga_core)
