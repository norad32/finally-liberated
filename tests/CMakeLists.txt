include(FetchContent)

FetchContent_Declare(
    Catch2
    URL https://codeload.github.com/catchorg/Catch2/tar.gz/2b60af89e23d28eefc081bc930831ee9d45ea58b
    URL_HASH SHA256=553e6c94498c42edaecc9c8459f1a320a7e4cf49155635cf7123212bb9f09cf2
    SYSTEM EXCLUDE_FROM_ALL FIND_PACKAGE_ARGS 3.8.1 CONFIG)

FetchContent_MakeAvailable(Catch2)

if(catch2_SOURCE_DIR)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
endif()

include(Catch)

function(add_game_tests target library)
    add_executable(${target} ${ARGN})
    # Tests may include private headers.
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/tests"
                                                 "${PROJECT_SOURCE_DIR}/src")
    target_compile_definitions(${target} PRIVATE FL_TEST_DIRECTORY="${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(${target} PRIVATE ${library} Catch2::Catch2WithMain)
    catch_discover_tests(${target})
endfunction()

add_game_tests(core_tests fl_core core/runtime_test.cpp core/text_test.cpp)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_game_tests(platform_tests fl_platform platform/linux/files_test.cpp
                   platform/linux/launch_test.cpp)
endif()

add_game_tests(io_tests fl_io io/catalogue_test.cpp io/data_test.cpp)

add_game_tests(battle_tests fl_battle)

add_game_tests(campaign_tests fl_campaign campaign/regiments_test.cpp campaign/regions_test.cpp)

add_game_tests(render_tests fl_render render/surface_test.cpp)
add_game_tests(ui_tests fl_ui ui/button_test.cpp ui/text_rows_test.cpp)

# Game fixtures destroy their Quick Battle and audio state even without a device.
add_game_tests(
    component_tests
    fl_audio
    audio/music_test.cpp
    audio/samples_test.cpp
    render/actions_test.cpp
    render/cel_test.cpp
    render/sheets_test.cpp
    render/sprites_test.cpp)
target_link_libraries(component_tests PRIVATE fl_ui fl_render)

if(FL_BUILD_GAME)
    add_game_tests(media_tests fl_media media/cinematic_test.cpp)

    add_game_tests(
        game_tests
        fl_game
        session_test.cpp
        battle_view/effects_test.cpp
        battle_view/poses_test.cpp
        campaign/strategic_map_test.cpp
        io/save_test.cpp
        io/save/flyer_pose_test.cpp
        io/save/archive_test.cpp
        io/save/battle_test.cpp
        io/save/battle_detachment_test.cpp
        io/save/battle_header_test.cpp
        io/save/battle_player_test.cpp
        io/save/battle_unit_test.cpp
        io/save/campaign_regiments_test.cpp
        io/save/campaign_regions_test.cpp
        io/save/campaign_test.cpp
        io/save/company_header_test.cpp
        io/save/detachment_header_test.cpp
        io/save/equipment_test.cpp
        io/save/losses_test.cpp
        io/save/moving_barrages_test.cpp
        io/save/header_test.cpp
        io/save/objectives_test.cpp
        io/save/player_header_test.cpp
        io/save/repair_test.cpp
        io/save/transfer_list_test.cpp
        io/save/roster_test.cpp
        io/save/roster_company_test.cpp
        io/save/roster_detachment_test.cpp
        io/save/save_game_test.cpp
        io/save/selection_test.cpp
        io/save/session_test.cpp
        io/save/squad_pose_test.cpp
        io/save/staging_test.cpp
        io/save/unit_header_test.cpp
        io/buildings_test.cpp
        ui/handover_and_deployment_test.cpp
        ui/battle_view_test.cpp
        ui/campaign_view_test.cpp
        ui/menu_test.cpp
        ui/options_test.cpp
        ui/quick_battle_test.cpp)
endif()

add_subdirectory(battle)
