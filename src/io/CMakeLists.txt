add_fl_library(fl_io data.cpp catalogue.cpp structures.cpp)
target_link_libraries(fl_io PRIVATE fl_platform)

if(FL_BUILD_GAME)
    target_sources(fl_game PRIVATE save.cpp)
    add_subdirectory(save)
endif()
