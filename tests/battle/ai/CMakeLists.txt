target_sources(battle_tests PRIVATE tile_score_test.cpp)

if(FL_BUILD_GAME)
    target_sources(battle_session_tests PRIVATE ai_test.cpp threat_test.cpp)
endif()
