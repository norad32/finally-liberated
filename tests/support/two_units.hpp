#pragma once

#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle_view/announcements.hpp"
#include "fl/battle_view/camera.hpp"
#include "fl/battle_view/effects.hpp"
#include "fl/battle_view/markers.hpp"
#include "fl/battle_view/poses.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/render/sprites.hpp"
#include "support/battle_feedback.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace test_support
{

// An Imperial unit faces an Ork unit four tiles away on open ground.
struct TwoUnits : BattleFeedback
{
    static constexpr int size = 24;
    Weapon gun{.range = 20, .penetration = 50, .rateOfFire = 1};
    UnitType foe{.cost = 100};
    std::unique_ptr<UnitArt> art = std::make_unique<UnitArt>();
    std::unique_ptr<UnitTiming> timing = std::make_unique<UnitTiming>();
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    Unit * shooter = &session->units.front();
    Unit * target = &session->units.at(1);
    uint32_t nextId{};
    std::vector<Event> events;

    TwoUnits()
    {
        battle_poses::listen(*game);
        battle_effects::listen(*game);
        battle_camera::listen(*game);
        battle_markers::listen(*game);
        battle_announcements::listen(*game);
        session->map.width = size;
        session->map.height = size;
        session->map.tiles.allocate(size_t{size} * size);
        REQUIRE(session->map.tiles);
        session->zoom = board::fullZoom;
        session->armies.front().armyType = army_type::imperial;
        session->armies.at(1).armyType = army_type::ork;
        type.count = 1;
        type.weaponsInSlot.front() = 1;
        type.baseHitChance.front() = 80;
        type.weapon.front() = &gun;
        type.cost = 100;
        shooter->position = {.x = 10, .y = 10};
        shooter->shotsRemaining = 1;
        add(foe, 1, {.x = 10, .y = 14});

        for (Unit & unit : std::span{session->units}.first(2))
        {
            unit.art = art.get();
            unit.timing = timing.get();
            unit.target = -1;
        }
    }

    void finishVolley()
    {
        for (int i = 0; (i < 1000) && (battle->shotCount > 0); i++)
        {
            advanceProjectiles(*game, 10);
        }
        REQUIRE(battle->shotCount == 0);
    }

    void recordEvents()
    {
        game->events.add([this](const Event & event) { events.push_back(event); });
    }

    Unit & add(const UnitType & unitType, int armyIndex, Position position)
    {
        Unit & unit = session->units.at(session->count++);
        unit = Unit{};
        unit.unitType = &unitType;
        unit.art = art.get();
        unit.timing = timing.get();
        unit.armyIndex = armyIndex;
        unit.position = position;
        unit.target = -1;
        nextId++;
        unit.id = UnitId{nextId};
        return unit;
    }
};

} // namespace test_support
