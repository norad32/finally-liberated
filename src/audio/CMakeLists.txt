add_fl_library(fl_audio battle_sound.cpp samples.cpp music.cpp)
target_include_directories(fl_audio PRIVATE "${PROJECT_BINARY_DIR}/generated")
target_link_libraries(fl_audio PRIVATE fl_battle fl_io fl_platform m)

# Only explicit fused operations may change rounding in the audio mixer.
set_source_files_properties(music.cpp samples.cpp PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
