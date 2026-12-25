add_fl_library(fl_battle
    grid.cpp
    map.cpp
    geometry.cpp
    deployment_zones.cpp
    sight.cpp
    weapons.cpp
    flight.cpp
    combat_rules.cpp
)
target_link_libraries(fl_battle PRIVATE fl_io fl_platform)

if(FL_BUILD_GAME)
    target_sources(fl_game PRIVATE
        deploy.cpp
        training.cpp
        routes.cpp
        motion.cpp
        transport.cpp
        turn.cpp
        combat.cpp
        projectiles.cpp
        pulse.cpp
        computer.cpp
        withdraw.cpp
    )
endif()
