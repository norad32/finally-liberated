target_sources(battle_tests PRIVATE
    ai_army_test.cpp
)

if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE
        ai_test.cpp
        threat_test.cpp
    )
endif()
