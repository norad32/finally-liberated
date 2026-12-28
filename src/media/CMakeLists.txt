find_package(PkgConfig REQUIRED)
pkg_check_modules(FFmpeg REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil)

add_fl_library(fl_media cinematic.cpp)
target_include_directories(fl_media PRIVATE "${PROJECT_BINARY_DIR}/generated")
target_compile_options(fl_media PRIVATE -ffp-contract=off)
target_link_libraries(fl_media PRIVATE fl_audio fl_io fl_platform PkgConfig::FFmpeg m)
