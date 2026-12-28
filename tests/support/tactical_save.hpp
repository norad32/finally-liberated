#pragma once

#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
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
        session.armies.at(1).companies = 1;
        session.armies.at(1).cards.front() = &card;
        session.armies.at(1).detachmentSlots.front() = 1;
        session.count = 2;
        first = {.unitType = &type, .armyIndex = 1, .id = UnitId{19}};
        second = {.unitType = &type, .armyIndex = 1, .id = UnitId{7}};
    }

    void splitDetachments()
    {
        session.armies.at(1).cards.at(1) = &card;
        session.armies.at(1).detachmentSlots.at(1) = 2;
        second.detachment = 1;
    }

    [[nodiscard]] std::string players() const
    {
        REQUIRE(store());
        const auto data = read("0.dat");
        // Empty human roster and map, then player count, two players, selection and empty lists.
        constexpr auto start = 6531;
        constexpr auto tail = 24;
        REQUIRE(data.size() >= start + tail);
        return data.substr(start, data.size() - start - tail);
    }
};

} // namespace test_support
