add_fl_library(fl_battle
    grid.cpp
    map.cpp
    geometry.cpp
    deployment_zones.cpp
    sight.cpp
    weapons.cpp
    flight.cpp
    combat_rules.cpp
    computer_army.cpp
)
target_link_libraries(fl_battle PRIVATE fl_io fl_platform)

if(FL_BUILD_GAME)
    target_sources(fl_game PRIVATE
        area_damage.cpp
        casualties.cpp
        close_combat.cpp
        computer.cpp
        damage.cpp
        deploy.cpp
        firing.cpp
        force_field.cpp
        impact.cpp
        morale.cpp
        motion.cpp
        projectiles.cpp
        pulse.cpp
        routes.cpp
        special_attacks.cpp
        targeting.cpp
        training.cpp
        transport.cpp
        turn.cpp
        volley.cpp
        withdraw.cpp
    )
endif()
