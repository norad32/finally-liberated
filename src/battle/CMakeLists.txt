add_fl_library(fl_battle)
target_link_libraries(
    fl_battle
    PUBLIC fl_io
    PRIVATE fl_platform)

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

# The running battle of the game, with its screen.
if(FL_BUILD_GAME)
    add_subdirectory(session)
endif()
