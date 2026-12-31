add_game_tests(ui_tests fl_ui button_test.cpp text_rows_test.cpp)

if(FL_BUILD_GAME)
    target_sources(
        game_tests
        PRIVATE battle_view_test.cpp campaign_view_test.cpp company_screen_test.cpp handover_and_deployment_test.cpp
                menu_test.cpp options_test.cpp quick_battle_test.cpp)
endif()
