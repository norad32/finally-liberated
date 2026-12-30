cmake_minimum_required(VERSION 4.5.2)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/version.txt" fl_release)
string(STRIP "${fl_release}" fl_release)

if(NOT fl_release MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+) - [A-Za-z0-9][A-Za-z0-9 .'-]*$")
    message(FATAL_ERROR "version.txt must contain 'major.minor.patch - Release title'")
endif()
set(fl_version "${CMAKE_MATCH_1}")

project(
    finally-liberated
    VERSION "${fl_version}"
    LANGUAGES CXX)

set_property(
    DIRECTORY
    APPEND
    PROPERTY CMAKE_CONFIGURE_DEPENDS version.txt)
configure_file(cmake/templates/version.hpp.in generated/fl/version.hpp @ONLY)

option(FL_LINUX64_SANITIZE "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(FL_BUILD_GAME "Build the game executable" ON)

# Shared build settings

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_COMPILE_WARNING_AS_ERROR ON)

add_library(fl_build INTERFACE)

target_compile_features(fl_build INTERFACE cxx_std_23)

target_compile_options(fl_build INTERFACE -Wall -Wextra -Wpedantic -Wshadow
                                          -Wno-missing-field-initializers)

if(FL_LINUX64_SANITIZE)
    target_compile_options(fl_build INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer
                                              -fno-sanitize-recover=all)

    target_link_options(fl_build INTERFACE -fsanitize=address,undefined)
endif()

include(cmake/EmbedAssets.cmake)
add_subdirectory(src)

if(PROJECT_IS_TOP_LEVEL)
    option(BUILD_TESTING "Build the Catch2 game tests" OFF)

    if(BUILD_TESTING)
        enable_testing()
        add_subdirectory(tests)
    endif()
endif()
