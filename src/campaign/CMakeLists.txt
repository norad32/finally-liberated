add_fl_library(fl_campaign regions.cpp forces.cpp)
target_link_libraries(fl_campaign PRIVATE fl_io)

if(FL_BUILD_GAME)
    target_sources(fl_game PRIVATE strategic_map.cpp)
endif()
