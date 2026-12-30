add_game_tests(battle_tests fl_battle ../support/allocation_failure.cpp)
# Wrap scalar operator new on Linux x86-64 for the low-memory tests.
target_link_options(battle_tests PRIVATE "LINKER:--wrap=_Znwm")

if(FL_BUILD_GAME)
    add_game_tests(battle_session_tests fl_game)
endif()

add_subdirectory(ai)
add_subdirectory(board)
add_subdirectory(combat)
add_subdirectory(deployment)
add_subdirectory(map)
add_subdirectory(movement)
add_subdirectory(simulation)
add_subdirectory(turn)
add_subdirectory(units)
add_subdirectory(weapons)
add_subdirectory(headless)

if(FL_BUILD_GAME)
    add_subdirectory(session)
endif()
