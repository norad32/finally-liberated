if(FL_BUILD_GAME)
    target_sources(battle_session_tests PRIVATE occupancy_test.cpp buildings_test.cpp
                                                travel_cost_test.cpp)
endif()
