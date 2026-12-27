target_sources(battle_tests PRIVATE
    combat_rules_test.cpp
    flight_test.cpp
)

if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE
        area_damage_test.cpp
        casualties_test.cpp
        close_combat_test.cpp
        damage_test.cpp
        firing_test.cpp
        morale_test.cpp
        projectiles_test.cpp
        targeting_test.cpp
    )
endif()
