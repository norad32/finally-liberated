target_sources(
    battle_tests
    PRIVATE allowance_test.cpp
            army_test.cpp
            deployment_edge_test.cpp
            formation_test.cpp
            squad_layout_test.cpp
            unit_test.cpp
            weapon_slots_test.cpp
            weapons_test.cpp)

if(FL_BUILD_GAME)
    target_sources(battle_session_tests PRIVATE pose_test.cpp)
endif()
