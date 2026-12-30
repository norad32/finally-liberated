target_sources(battle_tests PRIVATE recoil_test.cpp)

if(FL_BUILD_GAME)
    target_sources(
        battle_session_tests
        PRIVATE barrage_test.cpp
                barrage_missile_test.cpp
                bubble_chukka_test.cpp
                destruktor_rokkits_test.cpp
                fire_at_location_test.cpp
                firing_test.cpp
                flame_test.cpp
                kustom_kannon_test.cpp
                launch_test.cpp
                lifta_droppa_test.cpp
                projectiles_test.cpp
                moving_barrage_test.cpp
                shot_test.cpp
                vortex_missile_test.cpp
                warp_missile_test.cpp
                weirdboy_tower_test.cpp)
endif()
