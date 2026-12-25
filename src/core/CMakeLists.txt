add_library(fl_core STATIC runtime.cpp text.cpp)
target_include_directories(fl_core PUBLIC "${PROJECT_SOURCE_DIR}/inc")
target_link_libraries(fl_core PUBLIC fl_build)
