#pragma once

#include "fl/battle/army.hpp"
#include "fl/battle/unit.hpp"
#include "fl/core/input.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "fl/session.hpp"
#include "support/battle_files.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <string>

namespace test_support
{

// A hot-seat battle between two vehicles that can be saved and loaded.
struct QuickBattle : test_support::BattleFiles
{
    // Version 1090: two human rosters with one company and one detachment each.
    static constexpr size_t battleOffset = 10815;
    static constexpr size_t zoomOffset = battleOffset + 40;

    UnitType type{.key = 1, .cost = 100, .flags = 0x20U, .halfMovementRate = 10};
    UnitType flyer{.key = 2,
                   .auxiliarySpriteKey = 2,
                   .cost = 100,
                   .flags = unit_type_flag::flyer | unit_type_flag::strikeCraft};
    std::array<DetachmentCard, 2> cards{
        DetachmentCard{.key = 123, .experience = 1, .cost = 100, .count = 1, .unitTypes = {&type}},
        DetachmentCard{.key = 124, .experience = 1, .cost = 100, .count = 1, .unitTypes = {&flyer}},
    };
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};

    QuickBattle()
    {
        REQUIRE(game);
        game->root = root.c_str();
        game->saves = root.c_str();
        game->catalogue.detachmentCards = cards.data();
        game->catalogue.detachmentCardCount = cards.size();
        auto & session = game->session;
        session.flags = session_flag::quickBattle;
        session.armies.at(1).human = true;
        session.scenario = 0x1100;
        session.quick_battle_map = {'P', 'L', 'A', 'I', 'N', '.', 'M', 'P', 'P'};
        session.armyType = army_type::imperial;
        session.armies.front().armyType = army_type::ork;
        session.armies.at(1).armyType = army_type::imperial;
        session.enemyRegion = 1;
        session.turn = 1;
        session.zoom = 8;
        session.battle = std::make_unique<Battle>();
        session.armies.front().companies = 1;
        session.armies.at(1).companies = 1;
        session.armies.front().cards.front() = &cards.front();
        session.armies.at(1).cards.front() = &cards.front();
        session.armies.front().detachmentSlots.front() = 1;
        session.armies.at(1).detachmentSlots.front() = 1;
        session.armies.front().moraleScore = session.armies.at(1).moraleScore = 100;
        session.count = 2;

        for (int armyIndex = 0; armyIndex < 2; armyIndex++)
        {
            session.armies.at(armyIndex).roster.mask = 1;
            session.armies.at(armyIndex).roster.serial.front() = 1;
            session.armies.at(armyIndex).baseline.front() = 100;
            auto & unit = session.units.at(armyIndex);
            unit.unitType = &type;
            unit.flags = 3; // Both players see both vehicles on the open map.
            unit.armyIndex = armyIndex;
            unit.id = UnitId{static_cast<uint32_t>(17 + armyIndex)};
            unit.position = {.x = 35, .y = armyIndex == 0 ? 60 : 10, .facing = 16};
            unit.route.goal = unit.position;
            unit.movementPoints = 10;
        }
    }

    void addActiveAirStrike()
    {
        auto & session = game->session;
        session.armies.front().cards.at(1) = &cards.back();
        session.armies.front().detachmentSlots.at(1) = 2;
        session.armies.front().roster.serial.at(1) = 2;
        session.armies.front().baseline.at(1) = 100;
        session.armies.front().detachmentFlags.at(1) = 0x200000U;
        session.armies.front().moraleScore = 200;
        session.count = 3;
        auto & flight = session.units.at(2);
        flight.unitType = &flyer;
        flight.detachment = 1;
        flight.flags = unit_flag::flyer | 0x400000U;
        flight.id = UnitId{23};
        flight.position = {.x = 12, .y = 40, .facing = 18};
        flight.route.goal = flight.position;
        flight.altitude = 256;
        session.selected = 2;
        session.battle->priorSelection = 0;
        session.battle->airStrikeUsed = true;
        session.battle->airStrikeUnit = &flight;
    }

    void saveAndExit() const
    {
        REQUIRE(saveSlot(game.get(), 2, "Battle"));
        endSession(game.get());
        handleInput(game.get(), {.type = EventType::KeyboardFocus, .key = 1});
    }

    [[nodiscard]] std::string resave() const
    {
        REQUIRE(saveSlot(game.get(), 1, "Battle"));
        return read("1.dat");
    }
};

} // namespace test_support
