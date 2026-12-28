#pragma once

#include "fl/battle/grid.hpp"
#include <cstdint>
#include <expected>
#include <variant>
#include <vector>

struct BattleGame;

namespace battle_order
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

struct FireAtLocation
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

struct Entrench
{
    int unitIndex{};
};

struct Unentrench
{
    int unitIndex{};
};

struct MarkUnitDone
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
struct CycleUnit
{
    static constexpr bool allowedInReview = true;
};

struct CycleTarget
{
    static constexpr bool allowedInReview = true;
    int unitIndex{};
    int bank{};
};

struct SwitchWeaponSlot
{
    static constexpr bool allowedInReview = true;
    int unitIndex{};
};

struct CallAirStrike
{
};

// Selects the unit from before the air strike again.
struct RecallAirStrike
{
    static constexpr bool allowedInReview = true;
    static constexpr bool allowedWhileBusy = true;
};

struct FinishDetachment
{
    int detachment{};
};

struct StartPhase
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

struct SetFormation
{
    static constexpr bool allowedInReview = true;
    static constexpr bool allowedWhileBusy = true;
    static constexpr bool alwaysByPlayer = true;
    bool together{};
};

struct EndPhase
{
    static constexpr bool allowedInReview = true;
};

} // namespace battle_order

using BattleOrder = std::variant<battle_order::Move,
                                 battle_order::Fire,
                                 battle_order::FireAtLocation,
                                 battle_order::Charge,
                                 battle_order::ChangeAltitude,
                                 battle_order::Face,
                                 battle_order::Entrench,
                                 battle_order::Unentrench,
                                 battle_order::MarkUnitDone,
                                 battle_order::Embark,
                                 battle_order::Disembark,
                                 battle_order::Undo,
                                 battle_order::Select,
                                 battle_order::CycleUnit,
                                 battle_order::CycleTarget,
                                 battle_order::SwitchWeaponSlot,
                                 battle_order::CallAirStrike,
                                 battle_order::RecallAirStrike,
                                 battle_order::FinishDetachment,
                                 battle_order::StartPhase,
                                 battle_order::SetSpeed,
                                 battle_order::ShowRange,
                                 battle_order::SelectBank,
                                 battle_order::SetFormation,
                                 battle_order::EndPhase>;

enum class Rejection : uint8_t
{
    Busy,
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
    NoFlyer,
    AirStrikeUsed,
};

// An order of a player that changed the battle, with the animation step it was given in and the state it led to.
struct RecordedOrder
{
    uint32_t step{};
    uint32_t random{}; // The state of the generator before the order. Voices draw from it too.
    BattleOrder order;
    uint64_t hash{};
};

using OrderLog = std::vector<RecordedOrder>;

// Carries out an order for the army whose phase it is. As in the original, some orders work a
// little differently for the computer. For example, its vehicles fire without turning first.
std::expected<void, Rejection> submit(BattleGame & game, const BattleOrder & issuedOrder);
