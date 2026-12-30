#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>

namespace
{

struct ReplayState
{
    std::unique_ptr<Battlefield> battlefield = std::make_unique<Battlefield>();
    UnitType tank{.key = 1, .flags = unit_type_flag::vehicle};
    Random random{};

    ReplayState()
    {
        battlefield->count = 2;
        battlefield->units.front() = {.unitType = &tank, .id = UnitId{1}};
        battlefield->units.at(1) = {.unitType = &tank, .armyIndex = 1, .id = UnitId{2}};
    }

    [[nodiscard]] uint64_t hash() const { return stateHash(*battlefield, random); }

    [[nodiscard]] Projectile & launch() const
    {
        battlefield->battle = std::make_unique<Battle>();
        battlefield->battle->shotCount = 1;
        auto & shot = battlefield->battle->shots.front();
        shot.target = 1;
        return shot;
    }
};

} // namespace

TEST_CASE_METHOD(ReplayState, "StateHash_Should_IgnoreTheAddressOfAnEquivalentWeapon", "[battle][replay]")
{
    const Weapon gun{.key = 1045};
    const Weapon copy = gun;
    auto & unit = battlefield->units.front();
    unit.replacement = &gun;
    const auto before = hash();
    unit.replacement = &copy;
    CHECK(hash() == before);
}

TEST_CASE_METHOD(ReplayState, "StateHash_Should_DistinguishDifferentWeaponChoices", "[battle][replay]")
{
    const Weapon gun{.key = 1045};
    const Weapon other{.key = 1067};
    auto & unit = battlefield->units.front();
    unit.replacement = &gun;
    const auto before = hash();
    unit.replacement = &other;
    CHECK(hash() != before);
}

TEST_CASE_METHOD(ReplayState, "StateHash_Should_DistinguishBattleDiceSequences", "[battle][replay]")
{
    const auto before = hash();
    random.counter = 1;
    CHECK(hash() != before);
}

TEST_CASE_METHOD(ReplayState, "StateHash_Should_DistinguishPassengerLinks", "[battle][replay]")
{
    const UnitType transport{.key = 2, .flags = unit_type_flag::vehicle | unit_type_flag::transport, .transportCapacity = 1};
    battlefield->count = 3;
    battlefield->units.front().unitType = &transport;
    battlefield->units.at(2) = {.unitType = &transport, .id = UnitId{3}};
    auto & passenger = battlefield->units.at(1);
    passenger.armyIndex = 0;
    passenger.flags = unit_flag::embarked;
    passenger.transportId = battlefield->units.at(2).id;
    const auto before = hash();
    passenger.transportId = battlefield->units.front().id;
    CHECK(hash() != before);
}

TEST_CASE_METHOD(ReplayState, "StateHash_Should_DistinguishBuildingDamage", "[battle][replay]")
{
    Map & map = battlefield->map;
    map.objects.allocate(1);
    REQUIRE(map.objects);
    map.buildings = 1;
    map.objects.at(0).damage = 2;
    const auto before = hash();
    map.objects.at(0).damage = 1;
    CHECK(hash() != before);
}

TEST_CASE_METHOD(ReplayState, "StateHash_Should_IgnoreCosmeticDraws", "[battle][replay]")
{
    const auto before = hash();
    CosmeticRandom{random}.draw("replay");
    CHECK(hash() == before);
}

TEST_CASE_METHOD(ReplayState, "StateHash_Should_DistinguishShotsInFlightFromAnEmptySky", "[battle][replay]")
{
    const Weapon gun{.key = 1045};
    launch().weapon = &gun;
    const auto before = hash();
    battlefield->battle->shotCount = 0;
    CHECK(hash() != before);
}

TEST_CASE_METHOD(ReplayState, "StateHash_Should_DistinguishBarrageHops", "[battle][replay]")
{
    auto & shot = launch();
    shot.data = BarrageShot{.hops = 1};
    const auto before = hash();
    shot.data = BarrageShot{.hops = 2};
    CHECK(hash() != before);
}

TEST_CASE_METHOD(ReplayState, "StateHash_Should_DistinguishWarpMissileDamage", "[battle][replay]")
{
    auto & shot = launch();
    shot.data = WarpShot{.damage = 1};
    const auto before = hash();
    shot.data = WarpShot{.damage = 2};
    CHECK(hash() != before);
}

TEST_CASE_METHOD(ReplayState, "StateHash_Should_DistinguishFlameProgress", "[battle][replay]")
{
    auto & shot = launch();
    shot.data = FlameShot{.step = 1};
    const auto before = hash();
    shot.data = FlameShot{.step = 2};
    CHECK(hash() != before);
}

TEST_CASE_METHOD(ReplayState, "StateHash_Should_DistinguishMovingBarrageDirections", "[battle][replay]")
{
    battlefield->battle = std::make_unique<Battle>();
    battlefield->battle->movingBarrageCount = 1;
    const auto before = hash();
    battlefield->battle->movingBarrages.front().direction = 2;
    CHECK(hash() != before);
}
