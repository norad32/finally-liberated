target_sources(battle_tests PRIVATE
    deployment_zones_test.cpp
    placement_test.cpp
)

if(FL_BUILD_GAME)
    target_sources(game_tests PRIVATE
        deploy_test.cpp
    )
endif()
