if(FL_BUILD_GAME)
    target_sources(
        battle_session_tests
        PRIVATE motion_test.cpp orders_test.cpp range_overlay_test.cpp route_search_test.cpp
                step_test.cpp transport_test.cpp routed_units_test.cpp)
endif()
