if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE
        occupancy_test.cpp
        buildings_test.cpp
        travel_cost_test.cpp
    )
endif()
