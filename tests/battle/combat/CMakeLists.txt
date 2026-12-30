target_sources(battle_tests PRIVATE combat_rules_test.cpp flight_test.cpp)

if(FL_BUILD_GAME)
    target_sources(
        battle_session_tests
        PRIVATE area_damage_test.cpp
                losses_test.cpp
                close_combat_test.cpp
                damage_test.cpp
                impact_test.cpp
                morale_test.cpp
                targeting_test.cpp
                tower_power_test.cpp)
endif()
