if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE
        battle_order_test.cpp
        selection_test.cpp
        phase_test.cpp
    )
endif()
