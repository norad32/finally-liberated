target_sources(battle_tests PRIVATE air_support_test.cpp state_hash_test.cpp turn_test.cpp)

if(FL_BUILD_GAME)
    target_sources(battle_session_tests PRIVATE battle_order_test.cpp selection_test.cpp
                                                phase_test.cpp)
endif()
