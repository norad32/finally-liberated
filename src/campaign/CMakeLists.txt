add_fl_library(fl_campaign regions.cpp regiments.cpp)
target_link_libraries(fl_campaign PRIVATE fl_io)

if(FL_BUILD_GAME)
    target_sources(fl_game PRIVATE
        names.cpp
        regional_battle.cpp
        strategic_map.cpp
    )
endif()
