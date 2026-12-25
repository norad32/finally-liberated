include(FetchContent)

FetchContent_Declare(Catch2
    URL https://codeload.github.com/catchorg/Catch2/tar.gz/2b60af89e23d28eefc081bc930831ee9d45ea58b
    URL_HASH SHA256=553e6c94498c42edaecc9c8459f1a320a7e4cf49155635cf7123212bb9f09cf2
    SYSTEM EXCLUDE_FROM_ALL
    FIND_PACKAGE_ARGS 3.8.1 CONFIG
)

FetchContent_MakeAvailable(Catch2)

if(catch2_SOURCE_DIR)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
endif()

include(Catch)

function(add_game_tests target library)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE ${library} Catch2::Catch2WithMain)
    catch_discover_tests(${target})
endfunction()

add_game_tests(core_tests fl_core
    core/runtime_test.cpp
    core/text_test.cpp
)

add_game_tests(platform_tests fl_linux
    platform/linux/files_test.cpp
)

add_game_tests(game_tests fl_game
    battle/combat_test.cpp
    battle/flight_test.cpp
    battle/grid_test.cpp
    battle/projectiles_test.cpp
    battle/training_test.cpp
    battle/weapons_test.cpp
    battle/withdraw_test.cpp
    campaign/strategic_map_test.cpp
    io/catalog_test.cpp
    io/data_test.cpp
    io/save_test.cpp
    io/save/aircraft_pose_test.cpp
    io/save/battle_test.cpp
    io/save/battle_detachment_test.cpp
    io/save/battle_header_test.cpp
    io/save/battle_player_test.cpp
    io/save/battle_unit_test.cpp
    io/save/campaign_forces_test.cpp
    io/save/campaign_regions_test.cpp
    io/save/campaign_stage_test.cpp
    io/save/company_header_test.cpp
    io/save/detachment_header_test.cpp
    io/save/equipment_test.cpp
    io/save/fallen_test.cpp
    io/save/fields_test.cpp
    io/save/header_test.cpp
    io/save/objectives_test.cpp
    io/save/player_header_test.cpp
    io/save/reserves_test.cpp
    io/save/roster_test.cpp
    io/save/roster_company_test.cpp
    io/save/roster_detachment_test.cpp
    io/save/selection_test.cpp
    io/save/session_test.cpp
    io/save/squad_pose_test.cpp
    io/save/staging_test.cpp
    io/save/unit_header_test.cpp
    io/structures_test.cpp
    media/movie_test.cpp
    render/actions_test.cpp
    render/cel_test.cpp
    render/sheets_test.cpp
    render/sprites_test.cpp
    render/surface_test.cpp
    ui/battle_view_test.cpp
    ui/campaign_view_test.cpp
    ui/deployment_test.cpp
)

foreach(target IN ITEMS platform_tests game_tests)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(${target} PRIVATE FL_TEST_DIRECTORY="${CMAKE_CURRENT_BINARY_DIR}")
endforeach()
