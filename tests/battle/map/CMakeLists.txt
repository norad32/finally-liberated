target_sources(battle_tests PRIVATE
    geometry_test.cpp
    grid_test.cpp
    map_test.cpp
    sight_test.cpp
)

if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE
        structures_test.cpp
    )
endif()
