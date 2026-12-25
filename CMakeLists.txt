cmake_minimum_required(VERSION 4.5.2)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/version.txt" fl_version)
string(STRIP "${fl_version}" fl_version)

if(NOT fl_version MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "version.txt must contain a version in major.minor.patch format")
endif()

project(finally-liberated VERSION "${fl_version}" LANGUAGES CXX)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS version.txt)
configure_file(cmake/templates/version.hpp.in generated/fl/version.hpp @ONLY)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux"
   OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64"
   OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The native target requires Linux x86-64")
endif()

option(FL_LINUX64_SANITIZE "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

include(GNUInstallDirs)

find_package(SDL3 3.4 CONFIG REQUIRED)
find_package(PkgConfig REQUIRED)

pkg_check_modules(FFmpeg REQUIRED IMPORTED_TARGET
    libavformat
    libavcodec
    libavutil
)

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

# Game library

add_library(fl_game STATIC
    src/audio/battle_sound.cpp
    src/audio/samples.cpp
    src/audio/music.cpp
    src/media/movie.cpp

    src/io/data.cpp
    src/io/catalog.cpp
    src/io/structures.cpp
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

    src/render/surface.cpp
    src/render/terrain.cpp
    src/render/cel.cpp
    src/render/actions.cpp
    src/render/sheets.cpp
    src/render/sprites.cpp

    src/battle/grid.cpp
    src/battle/map.cpp
    src/battle/sight.cpp
    src/battle/weapons.cpp
    src/battle/deploy.cpp
    src/battle/training.cpp
    src/battle/routes.cpp
    src/battle/motion.cpp
    src/battle/transport.cpp
    src/battle/turn.cpp
    src/battle/combat.cpp
    src/battle/flight.cpp
    src/battle/projectiles.cpp
    src/battle/pulse.cpp
    src/battle/computer.cpp
    src/battle/withdraw.cpp

    src/campaign/regions.cpp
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

target_include_directories(fl_game PRIVATE
    src
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
)

target_link_libraries(fl_game
    PUBLIC fl_core
    PRIVATE fl_linux PkgConfig::FFmpeg m
)

# Only explicit fused operations may change rounding in the audio mixer.
set_source_files_properties(
    src/audio/music.cpp
    src/audio/samples.cpp
    src/media/movie.cpp
    PROPERTIES COMPILE_OPTIONS -ffp-contract=off
)

# Desktop player

add_executable(finally-liberated src/app/main.cpp)

target_include_directories(finally-liberated PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

target_link_libraries(finally-liberated PRIVATE
    fl_game
    SDL3::SDL3
)

install(TARGETS finally-liberated RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

if(PROJECT_IS_TOP_LEVEL)
    option(BUILD_TESTING "Build the Catch2 game tests" OFF)

    if(BUILD_TESTING)
        enable_testing()
        add_subdirectory(tests)
    endif()
endif()
