add_fl_library(fl_ui button.cpp quick_battle_state.cpp text_rows.cpp)
target_link_libraries(fl_ui PRIVATE fl_render fl_battle fl_io)

if(FL_BUILD_GAME)
    target_sources(
        fl_game
        PRIVATE handover_and_deployment.cpp
                battle_view.cpp
                campaign_view.cpp
                map_input.cpp
                menu.cpp
                deployment.cpp
                battle_input.cpp
                casualty_screen.cpp
                options.cpp
                picker.cpp
                setup.cpp
                codex.cpp
                quick_battle.cpp
                company_screen.cpp
                transfer_screen.cpp
                optional_weapons.cpp)
endif()
