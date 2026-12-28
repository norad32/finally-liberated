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
    uint32_t phase{};
    uint32_t actionMode{};
    uint32_t unused{};
    uint32_t bankMask{};
    int32_t round{};
    int32_t turn{};
    uint32_t forceFields{};
    int32_t region{};
    uint32_t review{};
    int32_t zoom{};

    static void fields(auto & file, auto & battle)
    {
        file(battle.viewer,
             battle.phase,
             battle.actionMode,
             battle.unused,
             battle.bankMask,
             battle.round,
             battle.turn,
             battle.forceFields,
             battle.region,
             battle.review,
             battle.zoom);
    }
};

// The original maps use the same record.
struct StructureRecord
{
    std::array<char, map_limits::structureNameBytes - 1> name{};
    int16_t x{};
    int16_t y{};
    uint32_t cost{};
    uint32_t ruinCost{};
    uint32_t damage{};
    uint8_t flags{};
    uint32_t collapseSet{};
    uint32_t collapseAction{};
    uint8_t resistance{};

    static void fields(auto & file, auto & structure)
    {
        file(structure.name,
             structure.x,
             structure.y,
             structure.cost,
             structure.ruinCost,
             structure.damage,
             structure.flags,
             structure.collapseSet,
             structure.collapseAction,
             structure.resistance);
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
    int32_t side{};
    int32_t edgeX{};
    int32_t edgeY{};
    int32_t controller{};
    int32_t unused2{};
    int32_t faction{};
    int32_t side2{};
    int32_t budget{};
    uint32_t map{};
    int32_t points{};
    std::array<char, game_limits::commanderBytes> commander{};

    static void fields(auto & file, auto & player)
    {
        file(player.companies,
             player.unused,
             player.side,
             player.edgeX,
             player.edgeY,
             player.controller,
             player.unused2,
             player.faction,
             player.side2,
             player.budget,
             player.map,
             player.points,
             player.commander);
    }
};

struct CompanyRecord
{
    uint32_t detachments{};
    uint32_t index{};
    std::array<uint32_t, 2> unused{};
    uint32_t heading{};
    std::array<uint32_t, 3> unused2{};
    uint16_t unused3{};

    static void fields(auto & file, auto & company)
    {
        file(company.detachments, company.index, company.unused, company.heading, company.unused2, company.unused3);
    }
};

// The units of each type follow in one run.
struct DetachmentRecord
{
    uint16_t facing{};
    uint16_t units{};
    uint16_t rows{};
    uint16_t columns{};
    uint32_t flags{};
    uint16_t side{};
    uint16_t slot{};
    uint16_t unused{};
    uint16_t points{};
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
             detachment.side,
             detachment.slot,
             detachment.unused,
             detachment.points,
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
    uint16_t movement{};
    uint16_t uses{};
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
             unit.movement,
             unit.uses,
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
    std::array<int8_t, game_limits::squadMembers> scatterX{};
    std::array<int8_t, game_limits::squadMembers> scatterX2{};
    std::array<int16_t, game_limits::squadMembers> x{};
    std::array<int16_t, game_limits::squadMembers> y{};
    uint16_t live{};
    int16_t secondHalf{};
    int16_t pose{};
    int16_t flags{};
    uint32_t transport{};
    int16_t transportMovementBudget{};
    uint16_t members{};

    static void fields(auto & file, auto & squad)
    {
        file(squad.scatterX,
             squad.scatterX2,
             squad.x,
             squad.y,
             squad.live,
             squad.secondHalf,
             squad.pose,
             squad.flags,
             squad.transport,
             squad.transportMovementBudget,
             squad.members);
    }
};

// Follows an aircraft.
struct AircraftRecord
{
    uint32_t altitude{};

    static void fields(auto & file, auto & aircraft) { file(aircraft.altitude); }
};

// Follows a unit with shields or damage slots.
struct EquipmentRecord
{
    uint8_t capacity{};
    uint8_t shieldsDown{};
    uint8_t damage{};
    uint8_t reserved{};
    uint16_t disabledSlots{};
    uint16_t markedSlots{};

    static void fields(auto & file, auto & equipment)
    {
        file(equipment.capacity,
             equipment.shieldsDown,
             equipment.damage,
             equipment.reserved,
             equipment.disabledSlots,
             equipment.markedSlots);
    }
};

// Follows the equipment of a Titan or Gargant.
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
    uint32_t strikeUsed{};
    uint32_t priorSelection{};

    static void fields(auto & file, auto & selection)
    {
        file(selection.selected, selection.laterTarget, selection.strikeUsed, selection.priorSelection);
    }
};

struct PulseRecord
{
    uint32_t page{};
    int32_t owner{};
    std::array<uint32_t, game_limits::pulseCells> terrain{};
    std::array<uint32_t, game_limits::pulseCells> height{};
    uint32_t marked{};
    uint16_t x{};
    int16_t y{};
    int32_t state{};

    static void fields(auto & file, auto & pulse)
    {
        file(pulse.page, pulse.owner, pulse.terrain, pulse.height, pulse.marked, pulse.x, pulse.y, pulse.state);
    }
};

// Follows a Pulsa Rokkit field, not a vortex.
struct PulseMotionRecord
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
