target_sources(battle_tests PRIVATE
    ai_army_test.cpp
    detachment_test.cpp
)

if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE
        auto_placement_test.cpp
        manual_placement_test.cpp
    )
endif()
