#pragma once

#include "fl/battle/grid.hpp"
#include <cstdint>
#include <expected>
#include <variant>

struct Game;

namespace battle_command
{

struct Move
{
    int unitIndex{};
    Position goal{};
    bool inFormation{};
};

struct Fire
{
    static constexpr int chooseTarget = -1;
    int unitIndex{};
    int bank{};
    int target{chooseTarget};
};

struct FireAtTile
{
    int unitIndex{};
    int bank{};
    Position tile{};
};

struct Charge
{
    int unitIndex{};
    int target{};
};

struct ChangeAltitude
{
    int unitIndex{};
    int change{};
};

struct Face
{
    int unitIndex{};
    int heading{};
};

struct DigIn
{
    int unitIndex{};
};

struct Hold
{
    int unitIndex{};
};

struct Embark
{
    int unitIndex{};
    int transport{};
};

struct Disembark
{
    int unitIndex{}; // The transport.
};

struct Undo
{
    int unitIndex{};
    bool inFormation{};
};

// Moves made so far can no longer be undone.
struct KeepMoves
{
};

struct CallAircraft
{
};

// Selects the unit from before the air strike again.
struct RecallAircraft
{
};

// The detachment gets no more orders this turn.
struct FinishDetachment
{
    int detachment{};
};

struct EndTurn
{
};

} // namespace battle_command

using Command = std::variant<battle_command::Move,
                             battle_command::Fire,
                             battle_command::FireAtTile,
                             battle_command::Charge,
                             battle_command::ChangeAltitude,
                             battle_command::Face,
                             battle_command::DigIn,
                             battle_command::Hold,
                             battle_command::Embark,
                             battle_command::Disembark,
                             battle_command::Undo,
                             battle_command::KeepMoves,
                             battle_command::CallAircraft,
                             battle_command::RecallAircraft,
                             battle_command::FinishDetachment,
                             battle_command::EndTurn>;

enum class Rejection : uint8_t
{
    Busy, // Another order is still under way.
    BattleOver,
    WrongUnit,
    Refused,
    WrongGround,
    NothingToUndo,
    NoTransport,
    TransportFull,
    TooTired,
    TooFar,
    TransportAirborne,
    NoPassengers,
    NoAircraft,
    StrikeUsed,
};

// Carries out an order for the army whose turn it is. As in the original, some orders work a
// little differently for the computer. For example, its vehicles fire without turning first.
std::expected<void, Rejection> submit(Game & game, const Command & command);
