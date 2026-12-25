find_package(SDL3 3.4 CONFIG REQUIRED)

add_executable(finally-liberated main.cpp)
target_include_directories(finally-liberated PRIVATE "${PROJECT_BINARY_DIR}/generated")
target_link_libraries(finally-liberated PRIVATE fl_game SDL3::SDL3)

include(GNUInstallDirs)
install(TARGETS finally-liberated RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
