# Select the backend for the target OS, including when cross-compiling.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_subdirectory(linux)
    add_library(fl_platform ALIAS fl_linux)
else()
    message(FATAL_ERROR "No Finally Liberated platform backend for ${CMAKE_SYSTEM_NAME}")
endif()
