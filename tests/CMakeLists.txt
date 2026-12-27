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
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(${target} PRIVATE FL_TEST_DIRECTORY="${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(${target} PRIVATE ${library} Catch2::Catch2WithMain)
    catch_discover_tests(${target})
endfunction()

add_game_tests(core_tests fl_core
    core/runtime_test.cpp
    core/text_test.cpp
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_game_tests(platform_tests fl_platform platform/linux/files_test.cpp)
endif()

add_game_tests(io_tests fl_io
    io/catalog_test.cpp
    io/data_test.cpp
)

add_game_tests(battle_tests fl_battle
    battle/ai_army_test.cpp
    battle/army_test.cpp
    battle/combat_rules_test.cpp
    battle/deployment_zones_test.cpp
    battle/flight_test.cpp
    battle/geometry_test.cpp
    battle/grid_test.cpp
    battle/map_test.cpp
    battle/mounts_test.cpp
    battle/sight_test.cpp
    battle/weapons_test.cpp
)

add_game_tests(campaign_tests fl_campaign
    campaign/forces_test.cpp
    campaign/regions_test.cpp
)

add_game_tests(render_tests fl_render render/surface_test.cpp)
add_game_tests(ui_tests fl_ui
    ui/button_test.cpp
    ui/text_rows_test.cpp
)

# Game fixtures destroy their Quick Battle and audio state even without a device.
add_game_tests(component_tests fl_audio
    audio/music_test.cpp
    audio/samples_test.cpp
    render/actions_test.cpp
    render/cel_test.cpp
    render/sheets_test.cpp
    render/sprites_test.cpp
)
target_link_libraries(component_tests PRIVATE fl_ui fl_render)

# Plays battles with the rules alone. It must not link to any other part of the game.
add_game_tests(headless_tests fl_battle headless/battle_test.cpp)

if(NOT FL_BUILD_GAME)
    return()
endif()

add_game_tests(media_tests fl_media media/movie_test.cpp)

add_game_tests(game_tests fl_game
    battle/ai_test.cpp
    battle/animation_test.cpp
    battle/area_damage_test.cpp
    battle/casualties_test.cpp
    battle/close_combat_test.cpp
    battle/command_test.cpp
    battle/damage_test.cpp
    battle/deploy_test.cpp
    battle/firing_test.cpp
    battle/loop_test.cpp
    battle/morale_test.cpp
    battle/occupancy_test.cpp
    battle/orders_test.cpp
    battle/phase_test.cpp
    battle/projectiles_test.cpp
    battle/replay_test.cpp
    battle/selection_test.cpp
    battle/route_search_test.cpp
    battle/motion_test.cpp
    battle/structures_test.cpp
    battle/targeting_test.cpp
    battle/threat_test.cpp
    battle/transport_test.cpp
    battle/travel_cost_test.cpp
    battle/turn_test.cpp
    battle/weapons/area_shot_test.cpp
    battle/weapons/barrage_missile_test.cpp
    battle/weapons/launch_test.cpp
    battle/weapons/lifta_droppa_test.cpp
    battle/weapons/pulse_field_test.cpp
    battle/weapons/shot_test.cpp
    battle/weapons/vortex_missile_test.cpp
    battle/weapons/warp_missile_test.cpp
    battle/withdraw_test.cpp
    session_test.cpp
    battle_view/effects_test.cpp
    campaign/strategic_map_test.cpp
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
    ui/announcement_test.cpp
    ui/battle_view_test.cpp
    ui/campaign_view_test.cpp
    ui/menu_test.cpp
)
