#include "fl/battle.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "support/skirmish.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{

// The computer looks at the map as the Ork player.
struct Threat : test_support::Skirmish
{
    std::vector<uint8_t> field = std::vector<uint8_t>(size_t{size} * size);

    Threat()
    {
        session->flags = match_flag::quickBattle;
        session->armies.front().companies = session->armies.at(1).companies = 1;
        gun.range = 5;
    }

    void see(const Unit & unit) { at(unit.position) = board::visibleTile; }
    uint8_t & at(Position position) { return field.at(cellIndex(session->map, position.x, position.y)); }
    [[nodiscard]] int visible() const { return visibleThreat(session, 1, field.data()); }
    [[nodiscard]] int pressure() const { return fieldPressure(session, 1, field.data()); }

    void hold(int owner) const
    {
        session->skirmish.objective_count = 1;
        session->objective_owner.front() = owner;
    }
};

} // namespace

TEST_CASE_METHOD(Threat, "VisibleThreat_Should_CountOnlyVisibleEnemies", "[battle][computer]")
{
    CHECK(visible() == 0);
    see(*target);
    CHECK(visible() == 0);
    see(*shooter);
    CHECK(visible() == 25);
}

TEST_CASE_METHOD(Threat, "VisibleThreat_Should_NotRiseAfterSecondEnemy", "[battle][computer]")
{
    see(*shooter);
    see(add(type, 0, {.x = 4, .y = 4}));
    see(add(type, 0, {.x = 6, .y = 4}));
    CHECK(visible() == 50);
}

TEST_CASE_METHOD(Threat, "EnemySight_Should_MarkTilesInRangeOfEnemies", "[battle][computer]")
{
    enemySight(session, 1, field.data());
    CHECK(at({.x = 10, .y = 13}) > 0);
    CHECK(at({.x = 10, .y = 18}) == 0);
}

TEST_CASE_METHOD(Threat, "EnemySight_Should_IgnoreDestroyedEnemies", "[battle][computer]")
{
    shooter->flags |= unit_flag::destroyed;
    enemySight(session, 1, field.data());
    CHECK(std::ranges::count(field, uint8_t{0}) == static_cast<std::ptrdiff_t>(field.size()));
}

TEST_CASE_METHOD(Threat, "FieldPressure_Should_AverageOwnTiles", "[battle][computer]")
{
    at(target->position) = 30;
    at(add(foe, 1, {.x = 4, .y = 4}).position) = 10;
    CHECK(pressure() == 20);
}

TEST_CASE_METHOD(Threat, "FieldPressure_Should_DependOnWhoHoldsObjective", "[battle][computer]")
{
    hold(0);
    CHECK(pressure() == 50);
    hold(1);
    CHECK(pressure() == -50);
    hold(-1);
    CHECK(pressure() == 0);
}

TEST_CASE_METHOD(Threat, "WeaponBounds_Should_LimitRangeToTwelveTiles", "[battle][computer]")
{
    gun.range = 40;
    gun.flags = weapon_flag::minimumRange;
    int maximum{};
    int minimum{};
    weaponBounds(shooter, &maximum, &minimum);
    CHECK(maximum == 12);
    CHECK(minimum == 10);
}
