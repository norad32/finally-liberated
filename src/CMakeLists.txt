# Keep the executable and archives at the build root for standalone callers.
if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
endif()

function(add_fl_library target)
    add_library(${target} STATIC ${ARGN})
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/src")
    target_link_libraries(${target} PUBLIC fl_core)
endfunction()

add_subdirectory(core)
add_subdirectory(platform)

# Each subsystem registers its live-session sources with the shared game target.
if(FL_BUILD_GAME)
    add_fl_library(fl_game)
    target_include_directories(fl_game PRIVATE "${PROJECT_BINARY_DIR}/generated")
endif()

add_subdirectory(io)
add_subdirectory(render)
add_subdirectory(battle)
add_subdirectory(battle_view)
add_subdirectory(campaign)
add_subdirectory(ui)
add_subdirectory(audio)

if(FL_BUILD_GAME)
    add_subdirectory(media)
    target_link_libraries(
        fl_game
        PRIVATE fl_media
                fl_ui
                fl_render
                fl_audio
                fl_campaign
                fl_battle
                fl_io
                fl_platform)
    add_subdirectory(app)
endif()
