add_fl_library(fl_render surface.cpp terrain.cpp cel.cpp actions.cpp sheets.cpp)
target_link_libraries(fl_render PRIVATE fl_battle fl_io fl_platform)

if(FL_BUILD_GAME)
    target_sources(fl_game PRIVATE sprites.cpp)
endif()
