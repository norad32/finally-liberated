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

add_executable(game_tests
    battle/grid_test.cpp
    campaign/strategic_map_test.cpp
    core/runtime_test.cpp
    io/catalog_test.cpp
    io/data_test.cpp
    media/movie_test.cpp
    platform/linux/files_test.cpp
    render/surface_test.cpp
    ui/deployment_test.cpp
)

target_link_libraries(game_tests PRIVATE
    fl_game
    fl_linux
    Catch2::Catch2WithMain
)

include(Catch)
catch_discover_tests(game_tests)
