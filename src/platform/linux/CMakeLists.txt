if(NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The Linux backend requires x86-64")
endif()

add_library(fl_linux STATIC files.cpp launch.cpp)
target_compile_definitions(fl_linux PRIVATE _POSIX_C_SOURCE=200809L)
target_link_libraries(fl_linux PUBLIC fl_core)
