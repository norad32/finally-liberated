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

target_compile_definitions(platform_tests PRIVATE FL_TEST_DIRECTORY="${CMAKE_CURRENT_BINARY_DIR}")

add_game_tests(game_tests fl_game
    battle/grid_test.cpp
    battle/weapons_test.cpp
    campaign/strategic_map_test.cpp
    io/catalog_test.cpp
    io/data_test.cpp
    media/movie_test.cpp
    render/surface_test.cpp
    ui/deployment_test.cpp
)
