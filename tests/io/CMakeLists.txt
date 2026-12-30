add_game_tests(io_tests fl_io catalogue_test.cpp data_test.cpp)

if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE buildings_test.cpp save_test.cpp)
    add_subdirectory(save)
endif()
