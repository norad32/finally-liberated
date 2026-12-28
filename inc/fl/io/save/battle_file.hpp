#pragma once

#include "fl/battle/effects.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/record_size.hpp"
#include "fl/session.hpp"
#include <array>
#include <cstdint>

// The records of a battle in the original save format, version 1090, in the order of the file.
// Fields called "unused" are always zero.
namespace save_io::battle_file
{

struct BattleRecord
{
    uint32_t viewer{};
    uint32_t activity{};
    uint32_t detachmentActivated{};
    uint32_t unused{};
    uint32_t bankMask{};
    int32_t turn{};
    int32_t currentPlayer{};
    uint32_t deflectorShields{};
    int32_t region{};
    uint32_t review{};
    int32_t zoom{};

    static void fields(auto & file, auto & battle)
    {
        file(battle.viewer,
             battle.activity,
             battle.detachmentActivated,
             battle.unused,
             battle.bankMask,
             battle.turn,
             battle.currentPlayer,
             battle.deflectorShields,
             battle.region,
             battle.review,
             battle.zoom);
    }
};

struct BuildingRecord
{
    std::array<char, map_limits::buildingNameBytes - 1> name{};
    int16_t x{};
    int16_t y{};
    uint32_t cost{};
    uint32_t ruinCost{};
    uint32_t damage{};
    uint8_t flags{};
    uint32_t collapseSet{};
    uint32_t collapseAction{};
    uint8_t resistance{};

    static void fields(auto & file, auto & building)
    {
        file(building.name,
             building.x,
             building.y,
             building.cost,
             building.ruinCost,
             building.damage,
             building.flags,
             building.collapseSet,
             building.collapseAction,
             building.resistance);
    }
};

struct ObjectiveRecord
{
    uint32_t unused{};
    uint32_t x{};
    uint32_t y{};
    int32_t owner{};

    static void fields(auto & file, auto & objective) { file(objective.unused, objective.x, objective.y, objective.owner); }
};

struct PlayerRecord
{
    uint32_t companies{};
    int32_t unused{};
    int32_t armyIndex{};
    int32_t edgeX{};
    int32_t edgeY{};
    int32_t controller{};
    int32_t unused2{};
    int32_t armyType{};
    int32_t secondArmyIndex{};
    int32_t resourcePoints{};
    uint32_t map{};
    int32_t moraleScore{};
    std::array<char, game_limits::armyLeaderBytes> armyLeader{};

    static void fields(auto & file, auto & player)
    {
        file(player.companies,
             player.unused,
             player.armyIndex,
             player.edgeX,
             player.edgeY,
             player.controller,
             player.unused2,
             player.armyType,
             player.secondArmyIndex,
             player.resourcePoints,
             player.map,
             player.moraleScore,
             player.armyLeader);
    }
};

struct CompanyRecord
{
    uint32_t detachments{};
    uint32_t index{};
    std::array<uint32_t, 2> unused{};
    uint32_t facing{};
    std::array<uint32_t, 3> unused2{};
    uint16_t unused3{};

    static void fields(auto & file, auto & company)
    {
        file(company.detachments, company.index, company.unused, company.facing, company.unused2, company.unused3);
    }
};

struct DetachmentRecord
{
    uint16_t facing{};
    uint16_t units{};
    uint16_t rows{};
    uint16_t columns{};
    uint32_t flags{};
    uint16_t armyIndex{};
    uint16_t detachmentSlot{};
    uint16_t unused{};
    uint16_t detachmentCost{};
    uint16_t experience{};
    int16_t losses{};
    uint16_t card{};
    std::array<uint16_t, 4> unitTypes{};
    std::array<uint16_t, 4> live{};

    static void fields(auto & file, auto & detachment)
    {
        file(detachment.facing,
             detachment.units,
             detachment.rows,
             detachment.columns,
             detachment.flags,
             detachment.armyIndex,
             detachment.detachmentSlot,
             detachment.unused,
             detachment.detachmentCost,
             detachment.experience,
             detachment.losses,
             detachment.card,
             detachment.unitTypes,
             detachment.live);
    }
};

struct RunRecord
{
    uint8_t length{};
    uint8_t direction{};

    static void fields(auto & file, auto & run) { file(run.length, run.direction); }
};

struct UnitRecord
{
    int16_t x{};
    int16_t y{};
    uint32_t flags{};
    uint16_t movementPoints{};
    uint16_t shotsRemaining{};
    uint16_t snapFireShots{};
    uint16_t facing{};
    int16_t formationX{};
    int16_t formationY{};
    int16_t goalX{};
    int16_t goalY{};
    uint32_t runCount{};
    std::array<RunRecord, game_limits::routeSegments> runs{};
    uint32_t replacement{};
    uint16_t frame{};
    uint32_t id{};
    uint16_t engagements{};

    static void fields(auto & file, auto & unit)
    {
        file(unit.x,
             unit.y,
             unit.flags,
             unit.movementPoints,
             unit.shotsRemaining,
             unit.snapFireShots,
             unit.facing,
             unit.formationX,
             unit.formationY,
             unit.goalX,
             unit.goalY,
             unit.runCount,
             unit.runs,
             unit.replacement,
             unit.frame,
             unit.id,
             unit.engagements);
    }
};

// Follows a squad. The original writes the horizontal offsets twice instead of both axes.
struct SquadRecord
{
    std::array<int8_t, game_limits::squadMembers> memberOffsetsX{};
    std::array<int8_t, game_limits::squadMembers> duplicateMemberOffsetsX{};
    std::array<int16_t, game_limits::squadMembers> x{};
    std::array<int16_t, game_limits::squadMembers> y{};
    uint16_t live{};
    int16_t secondHalf{};
    int16_t pose{};
    int16_t flags{};
    uint32_t transport{};
    int16_t initialTransportMovementPoints{};
    uint16_t squadMembers{};

    static void fields(auto & file, auto & squad)
    {
        file(squad.memberOffsetsX,
             squad.duplicateMemberOffsetsX,
             squad.x,
             squad.y,
             squad.live,
             squad.secondHalf,
             squad.pose,
             squad.flags,
             squad.transport,
             squad.initialTransportMovementPoints,
             squad.squadMembers);
    }
};

struct FlyerRecord
{
    uint32_t altitude{};

    static void fields(auto & file, auto & flyer) { file(flyer.altitude); }
};

struct EquipmentRecord
{
    uint8_t shields{};
    uint8_t shieldsDown{};
    uint8_t hitsTaken{};
    uint8_t reserved{};
    uint16_t disabledWeaponSlotsAndDrive{};
    uint16_t markedWeaponSlotsAndDrive{};

    static void fields(auto & file, auto & equipment)
    {
        file(equipment.shields,
             equipment.shieldsDown,
             equipment.hitsTaken,
             equipment.reserved,
             equipment.disabledWeaponSlotsAndDrive,
             equipment.markedWeaponSlotsAndDrive);
    }
};

struct TitanRecord
{
    std::array<int32_t, record_size::weaponSlots> quantity{};
    std::array<int32_t, record_size::weaponSlots> weapons{};
    std::array<uint32_t, game_limits::spritePages> pages{};

    static void fields(auto & file, auto & titan) { file(titan.quantity, titan.weapons, titan.pages); }
};

// Units are stored as their number plus one. Zero means none.
struct SelectionRecord
{
    uint32_t selected{};
    uint32_t laterTarget{};
    uint32_t airStrikeUsed{};
    uint32_t priorSelection{};

    static void fields(auto & file, auto & selection)
    {
        file(selection.selected, selection.laterTarget, selection.airStrikeUsed, selection.priorSelection);
    }
};

struct MovingBarrageRecord
{
    uint32_t page{};
    int32_t owner{};
    std::array<uint32_t, game_limits::movingBarrageTiles> terrain{};
    std::array<uint32_t, game_limits::movingBarrageTiles> height{};
    uint32_t marked{};
    uint16_t x{};
    int16_t y{};
    int32_t state{};

    static void fields(auto & file, auto & movingBarrage)
    {
        file(movingBarrage.page,
             movingBarrage.owner,
             movingBarrage.terrain,
             movingBarrage.height,
             movingBarrage.marked,
             movingBarrage.x,
             movingBarrage.y,
             movingBarrage.state);
    }
};

struct MovingBarrageMotionRecord
{
    int32_t radius{};
    int32_t direction{};

    static void fields(auto & file, auto & motion) { file(motion.radius, motion.direction); }
};

struct LossRecord
{
    uint16_t column{};
    int16_t row{};
    uint16_t x{};
    int16_t y{};
    int32_t unitType{};
    uint16_t frame{};

    static void fields(auto & file, auto & loss) { file(loss.column, loss.row, loss.x, loss.y, loss.unitType, loss.frame); }
};

} // namespace save_io::battle_file
