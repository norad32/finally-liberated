if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE
        motion_test.cpp
        occupancy_test.cpp
        orders_test.cpp
        route_search_test.cpp
        transport_test.cpp
        travel_cost_test.cpp
        withdraw_test.cpp
    )
endif()
