#pragma once

#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/session.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>

namespace test_support
{

struct TacticalSave : BattleSave
{
    Session & session = game->session;
    UnitType type{.key = 101, .flags = 0x20U};
    const DetachmentCard card{.key = 123, .count = 2, .unitTypes = {&type, &type}};
    Unit & first = session.units.front();
    Unit & second = session.units.at(1);

    TacticalSave()
    {
        session.companies.at(1) = 1;
        session.opponent.front() = &card;
        session.enemyDetachmentSlot.front() = 1;
        session.count = 2;
        first = {.unitType = &type, .side = 1, .id = UnitId{19}};
        second = {.unitType = &type, .side = 1, .id = UnitId{7}};
    }

    void splitDetachments()
    {
        session.opponent.at(1) = &card;
        session.enemyDetachmentSlot.at(1) = 2;
        second.detachment = 1;
    }

    [[nodiscard]] std::string players() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        const auto data = read("0.dat");
        // Empty human roster and map, then player count, two players, selection and empty lists.
        constexpr auto start = 6531;
        constexpr auto tail = 24;
        REQUIRE(data.size() >= start + tail);
        return data.substr(start, data.size() - start - tail);
    }
};

} // namespace test_support
