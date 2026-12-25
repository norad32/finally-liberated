cmake_minimum_required(VERSION 4.5.2)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/version.txt" fl_release)
string(STRIP "${fl_release}" fl_release)

if(NOT fl_release MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+) - [A-Za-z0-9][A-Za-z0-9 .'-]*$")
    message(FATAL_ERROR "version.txt must contain 'major.minor.patch - Release title'")
endif()
set(fl_version "${CMAKE_MATCH_1}")

project(finally-liberated VERSION "${fl_version}" LANGUAGES CXX)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS version.txt)
configure_file(cmake/templates/version.hpp.in generated/fl/version.hpp @ONLY)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux"
   OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64"
   OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The native target requires Linux x86-64")
endif()

option(FL_LINUX64_SANITIZE "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(FL_BUILD_GAME "Build the game executable" ON)

# Shared build settings

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_COMPILE_WARNING_AS_ERROR ON)

add_library(fl_build INTERFACE)

target_compile_features(fl_build INTERFACE cxx_std_23)

target_compile_options(fl_build INTERFACE
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wno-missing-field-initializers
)

if(FL_LINUX64_SANITIZE)
    target_compile_options(fl_build INTERFACE
        -fsanitize=address,undefined
        -fno-omit-frame-pointer
        -fno-sanitize-recover=all
    )

    target_link_options(fl_build INTERFACE -fsanitize=address,undefined)
endif()

include(cmake/EmbedAssets.cmake)

# Shared runtime and text services

add_library(fl_core STATIC
    src/core/runtime.cpp
    src/core/text.cpp
)

target_include_directories(fl_core PUBLIC inc)
target_link_libraries(fl_core PUBLIC fl_build)

# Linux platform services

add_library(fl_linux STATIC src/platform/linux/files.cpp)

target_compile_definitions(fl_linux PRIVATE _POSIX_C_SOURCE=200809L)
target_link_libraries(fl_linux PUBLIC fl_core)

# Components expose the public headers through core. Implementation headers
# and any generated assets stay private to their consumers.

function(add_fl_library target)
    add_library(${target} STATIC ${ARGN})
    target_include_directories(${target} PRIVATE src)
    target_link_libraries(${target} PUBLIC fl_core)
endfunction()

add_fl_library(fl_io
    src/io/data.cpp
    src/io/catalog.cpp
    src/io/structures.cpp
)
target_link_libraries(fl_io PRIVATE fl_linux)

add_fl_library(fl_battle
    src/battle/grid.cpp
    src/battle/map.cpp
    src/battle/sight.cpp
    src/battle/weapons.cpp
    src/battle/flight.cpp
)
target_link_libraries(fl_battle PRIVATE fl_io fl_linux)

add_fl_library(fl_campaign src/campaign/regions.cpp)
target_link_libraries(fl_campaign PRIVATE fl_io)

add_fl_library(fl_render
    src/render/surface.cpp
    src/render/terrain.cpp
    src/render/cel.cpp
    src/render/actions.cpp
    src/render/sheets.cpp
)
target_link_libraries(fl_render PRIVATE fl_battle fl_io fl_linux)

add_fl_library(fl_ui
    src/ui/button.cpp
    src/ui/quick_state.cpp
)
target_link_libraries(fl_ui PRIVATE fl_render fl_battle fl_io)

# Only explicit fused operations may change rounding in the audio mixer.
add_fl_library(fl_audio
    src/audio/battle_sound.cpp
    src/audio/samples.cpp
    src/audio/music.cpp
)
target_include_directories(fl_audio PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(fl_audio PRIVATE fl_battle fl_io fl_linux m)
set_source_files_properties(
    src/audio/music.cpp
    src/audio/samples.cpp
    PROPERTIES COMPILE_OPTIONS -ffp-contract=off
)

if(FL_BUILD_GAME)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(FFmpeg REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil)

    add_fl_library(fl_media src/media/movie.cpp)
    target_include_directories(fl_media PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_compile_options(fl_media PRIVATE -ffp-contract=off)
    target_link_libraries(fl_media PRIVATE fl_audio fl_io fl_linux PkgConfig::FFmpeg m)

    # Live sessions, painting and navigation still call one another.
    add_fl_library(fl_game
        src/io/save.cpp
        src/io/save/aircraft_pose.cpp
        src/io/save/battle.cpp
        src/io/save/battle_detachment.cpp
        src/io/save/battle_header.cpp
        src/io/save/battle_player.cpp
        src/io/save/battle_unit.cpp
        src/io/save/campaign_forces.cpp
        src/io/save/campaign_regions.cpp
        src/io/save/campaign_stage.cpp
        src/io/save/company_header.cpp
        src/io/save/detachment_header.cpp
        src/io/save/equipment.cpp
        src/io/save/fallen.cpp
        src/io/save/fields.cpp
        src/io/save/header.cpp
        src/io/save/objectives.cpp
        src/io/save/player_header.cpp
        src/io/save/reserves.cpp
        src/io/save/roster.cpp
        src/io/save/roster_company.cpp
        src/io/save/roster_detachment.cpp
        src/io/save/selection.cpp
        src/io/save/session.cpp
        src/io/save/squad_pose.cpp
        src/io/save/staging.cpp
        src/io/save/unit_header.cpp

        src/render/sprites.cpp

        src/battle/deploy.cpp
        src/battle/training.cpp
        src/battle/routes.cpp
        src/battle/motion.cpp
        src/battle/transport.cpp
        src/battle/turn.cpp
        src/battle/combat.cpp
        src/battle/projectiles.cpp
        src/battle/pulse.cpp
        src/battle/computer.cpp
        src/battle/withdraw.cpp

        src/campaign/strategic_map.cpp

        src/ui/battle_view.cpp
        src/ui/campaign_view.cpp
        src/ui/menu.cpp
        src/ui/deployment.cpp
        src/ui/tactical.cpp
        src/ui/result.cpp
        src/ui/settings.cpp
        src/ui/picker.cpp
        src/ui/setup.cpp
        src/ui/codex.cpp
        src/ui/quick.cpp
        src/ui/roster.cpp
        src/ui/transfer.cpp
        src/ui/armory.cpp
    )
    target_include_directories(fl_game PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(fl_game PRIVATE
        fl_media fl_ui fl_render fl_audio fl_campaign fl_battle fl_io fl_linux
    )

    # Game executable
    find_package(SDL3 3.4 CONFIG REQUIRED)
    add_executable(finally-liberated src/app/main.cpp)
    target_include_directories(finally-liberated PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(finally-liberated PRIVATE fl_game SDL3::SDL3)

    include(GNUInstallDirs)
    install(TARGETS finally-liberated RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

if(PROJECT_IS_TOP_LEVEL)
    option(BUILD_TESTING "Build the Catch2 game tests" OFF)

    if(BUILD_TESTING)
        enable_testing()
        add_subdirectory(tests)
    endif()
endif()
