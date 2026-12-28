if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE
        motion_test.cpp
        orders_test.cpp
        range_overlay_test.cpp
        route_search_test.cpp
        transport_test.cpp
        withdraw_test.cpp
    )
endif()
