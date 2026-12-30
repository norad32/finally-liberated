add_game_tests(render_tests fl_render surface_test.cpp)
target_sources(component_tests PRIVATE actions_test.cpp cel_test.cpp sheets_test.cpp
                                       sprites_test.cpp)
