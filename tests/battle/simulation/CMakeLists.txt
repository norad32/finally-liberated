target_sources(battle_tests PRIVATE simulation_test.cpp)

if(FL_BUILD_GAME)
    target_sources(battle_session_tests PRIVATE battle_activity_test.cpp)
endif()
