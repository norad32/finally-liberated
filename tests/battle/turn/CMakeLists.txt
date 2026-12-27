if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE
        command_test.cpp
        phase_test.cpp
        selection_test.cpp
        turn_test.cpp
    )
endif()
