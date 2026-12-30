#include "fl/battle/state_hash.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>

namespace
{

// Structs have padding and pointers, so list their fields.
class Hash
{
    uint64_t value_{0xcbf29ce484222325U};

public:
    template <typename... Values>
    void add(const Values &... values)
    {
        (addOne(values), ...);
    }

    [[nodiscard]] uint64_t value() const { return value_; }

private:
    template <typename Value>
    void addOne(const Value & value)
    {
        if constexpr (std::ranges::range<Value>)
        {
            for (const auto & item : value)
            {
                addOne(item);
            }
        }
        else if constexpr (std::is_enum_v<Value>)
        {
            addOne(std::to_underlying(value));
        }
        else
        {
            static_assert(std::is_integral_v<Value>);
            constexpr uint64_t prime = 0x100000001b3U;
            value_ = (value_ ^ static_cast<uint64_t>(value)) * prime;
        }
    }
};

int keyOf(const Weapon * weapon)
{
    return weapon == nullptr ? 0 : weapon->key;
}

void addPosition(Hash & hash, Position position)
{
    hash.add(position.x, position.y, position.facing);
}

void addUnit(Hash & hash, const Unit & unit)
{
    hash.add(unit.id, unit.unitType->key, unit.armyIndex, unit.detachment, unit.flags, unit.altitude, unit.flightFloor);
    addPosition(hash, unit.position);
    hash.add(unit.movementPoints, unit.shotsRemaining, unit.snapFireShots, unit.engagements, unit.target);
    hash.add(unit.disabledWeaponSlotsAndDrive,
             unit.markedWeaponSlotsAndDrive,
             unit.damagedSystems,
             unit.shields,
             unit.shieldsDown,
             unit.hitsTaken);
    hash.add(keyOf(unit.replacement),
             unit.quantity,
             unit.squadMemberDelays,
             unit.memberOffsets,
             unit.entrenched,
             unit.entrenching,
             unit.detached,
             unit.unplaced);

    for (const Weapon * weapon : unit.weaponSlots)
    {
        hash.add(keyOf(weapon));
    }

    hash.add(unit.transportId ? std::to_underlying(*unit.transportId) : 0U,
             unit.passengerOrder,
             unit.initialTransportMovementPoints);
    hash.add(unit.undo.valid, unit.arrived, unit.reserved, unit.stripped);
    hash.add(unit.route.active, unit.route.rotating, unit.route.charging, unit.route.resume, unit.route.count);
}

void addArmy(Hash & hash, const Army & army)
{
    hash.add(army.moraleScore, army.detachmentFlags, army.missingUnits, army.baseline, army.losses);
}

void addMap(Hash & hash, const Map & map)
{
    constexpr unsigned rangeMarks = 3U;

    for (const Tile & tile : map.tiles.view())
    {
        hash.add(tile.terrain, tile.feature & ~rangeMarks, tile.crossings, tile.objective, tile.reserved, tile.sealed);
    }

    for (const Building & building : map.objects.view().first(static_cast<size_t>(map.buildings)))
    {
        hash.add(building.x, building.y, building.cost, building.damage, building.resistance);
    }
}

int payloadOf(const Projectile & shot)
{
    if (const auto * barrage = std::get_if<BarrageShot>(&shot.data))
    {
        return barrage->hops;
    }

    if (const auto * warp = std::get_if<WarpShot>(&shot.data))
    {
        return warp->damage;
    }

    const auto * flame = std::get_if<FlameShot>(&shot.data);
    return flame != nullptr ? flame->step : 0;
}

void addShots(Hash & hash, const Battle & battle)
{
    for (const Projectile & shot : std::span{battle.shots}.first(static_cast<size_t>(battle.shotCount)))
    {
        hash.add(keyOf(shot.weapon), shot.source, shot.target, shot.result, shot.hits, shot.area, payloadOf(shot));
        addPosition(hash, shot.tile);
    }

    for (const MovingBarrage & movingBarrage :
         std::span{battle.movingBarrages}.first(static_cast<size_t>(battle.movingBarrageCount)))
    {
        hash.add(keyOf(movingBarrage.weapon),
                 movingBarrage.owner,
                 movingBarrage.state,
                 movingBarrage.radius,
                 movingBarrage.direction,
                 movingBarrage.stage);
        addPosition(hash, movingBarrage.centre);
    }
}

} // namespace

uint64_t stateHash(const Battlefield & battlefield, const Random & random)
{
    Hash hash;
    hash.add(random.counter,
             battlefield.selected,
             battlefield.currentPlayer,
             battlefield.turn,
             battlefield.review,
             battlefield.detachmentActivated,
             battlefield.objectiveOwner);

    for (const Army & army : std::span{battlefield.armies}.first(static_cast<size_t>(battlefield.armyCount)))
    {
        addArmy(hash, army);
    }

    for (const Unit & unit : battlefield.allUnits())
    {
        addUnit(hash, unit);
    }

    addMap(hash, battlefield.map);

    if (battlefield.battle)
    {
        hash.add(battlefield.battle->activity.code(), battlefield.battle->bank, battlefield.battle->noSelection);
        const auto & cheats = battlefield.battle->cheats;
        hash.add(cheats.eyeOfTerror, cheats.cleansingFire, cheats.whiteDwarf);
        addShots(hash, *battlefield.battle);
    }

    return hash.value();
}
