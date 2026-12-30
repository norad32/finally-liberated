add_game_tests(campaign_tests fl_campaign regiments_test.cpp regions_test.cpp)

if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE strategic_map_test.cpp)
endif()
