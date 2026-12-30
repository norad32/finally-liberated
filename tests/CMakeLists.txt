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

# Game fixtures destroy their Quick Battle and audio state even without a device.
add_game_tests(component_tests fl_audio)
target_link_libraries(component_tests PRIVATE fl_ui fl_render)

if(FL_BUILD_GAME)
    add_game_tests(game_tests fl_game session_test.cpp)
    add_subdirectory(battle_view)
    add_subdirectory(media)
endif()

add_subdirectory(core)
add_subdirectory(platform)
add_subdirectory(io)
add_subdirectory(audio)
add_subdirectory(battle)
add_subdirectory(campaign)
add_subdirectory(render)
add_subdirectory(ui)
