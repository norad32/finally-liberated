#pragma once

#include "fl/battle/grid.hpp"
#include <cstdint>
#include <expected>
#include <variant>
#include <vector>

struct BattleGame;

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

// Costs no movement.
struct LeaveCover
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

// Takes back every move since the unit was selected, also those of units that moved in formation with it.
struct Undo
{
    int unitIndex{};
};

struct Select
{
    static constexpr bool allowedInReview = true;
    int unitIndex{};
};

// Moves made so far can no longer be undone.
struct SelectNext
{
    static constexpr bool allowedInReview = true;
};

struct CycleTarget
{
    static constexpr bool allowedInReview = true;
    int unitIndex{};
    int bank{};
};

// Switches between the two weapons of the third bank.
struct SwitchMount
{
    static constexpr bool allowedInReview = true;
    int unitIndex{};
};

struct CallAircraft
{
};

// Selects the unit from before the air strike again.
struct RecallAircraft
{
    static constexpr bool allowedInReview = true;
    static constexpr bool allowedWhileBusy = true;
};

// The detachment gets no more orders this turn.
struct FinishDetachment
{
    int detachment{};
};

// Continues after the card that announces the next army.
struct StartTurn
{
    static constexpr bool allowedInReview = true;
    static constexpr bool allowedWhileBusy = true;
    static constexpr bool alwaysByPlayer = true;
};

struct SetSpeed
{
    static constexpr bool allowedInReview = true;
    static constexpr bool allowedWhileBusy = true;
    static constexpr bool alwaysByPlayer = true;
    static constexpr int fastest = 5;
    int speed{};
};

// Sets what the map shows: nothing, movement or weapon range. As in the original, the search for the
// range also changes which tiles count as occupied.
struct ShowRange
{
    static constexpr bool allowedInReview = true;
    static constexpr bool allowedWhileBusy = true;
    static constexpr bool alwaysByPlayer = true;
    static constexpr int modes = 3;
    int mode{};
};

struct SelectBank
{
    static constexpr bool allowedInReview = true;
    static constexpr bool allowedWhileBusy = true;
    static constexpr bool alwaysByPlayer = true;
    int bank{};
};

// Whether the rest of the detachment follows the unit.
struct SetFormation
{
    static constexpr bool allowedInReview = true;
    static constexpr bool allowedWhileBusy = true;
    static constexpr bool alwaysByPlayer = true;
    bool together{};
};

struct EndTurn
{
    static constexpr bool allowedInReview = true;
};

} // namespace battle_command

using Command = std::variant<battle_command::Move,
                             battle_command::Fire,
                             battle_command::FireAtTile,
                             battle_command::Charge,
                             battle_command::ChangeAltitude,
                             battle_command::Face,
                             battle_command::DigIn,
                             battle_command::LeaveCover,
                             battle_command::Hold,
                             battle_command::Embark,
                             battle_command::Disembark,
                             battle_command::Undo,
                             battle_command::Select,
                             battle_command::SelectNext,
                             battle_command::CycleTarget,
                             battle_command::SwitchMount,
                             battle_command::CallAircraft,
                             battle_command::RecallAircraft,
                             battle_command::FinishDetachment,
                             battle_command::StartTurn,
                             battle_command::SetSpeed,
                             battle_command::ShowRange,
                             battle_command::SelectBank,
                             battle_command::SetFormation,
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

// An order of a player that changed the battle, with the animation step it was given in and the state it led to.
struct RecordedCommand
{
    uint32_t step{};
    uint32_t random{}; // The state of the generator before the order. Voices draw from it too.
    Command command;
    uint64_t hash{};
};

using CommandLog = std::vector<RecordedCommand>;

// Carries out an order for the army whose turn it is. As in the original, some orders work a
// little differently for the computer. For example, its vehicles fire without turning first.
std::expected<void, Rejection> submit(BattleGame & game, const Command & command);
