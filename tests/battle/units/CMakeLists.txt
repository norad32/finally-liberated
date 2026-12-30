target_sources(battle_tests PRIVATE army_test.cpp weapon_slots_test.cpp unit_test.cpp
                                    weapons_test.cpp)

if(FL_BUILD_GAME)
    target_sources(battle_session_tests PRIVATE pose_test.cpp)
endif()
