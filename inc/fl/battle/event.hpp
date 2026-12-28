#pragma once

#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

struct Structure;
struct Weapon;

namespace battle_event
{

struct MotionStarted
{
    int unitIndex{};
    bool operator==(const MotionStarted &) const = default;
};

struct MotionStopped
{
    int unitIndex{};
    bool operator==(const MotionStopped &) const = default;
};

struct ShotFired
{
    int unitIndex{};
    const Weapon * weapon{};
    bool operator==(const ShotFired &) const = default;
};

struct CloseCombatStrike
{
    int unitIndex{};
    const Weapon * weapon{};
    bool operator==(const CloseCombatStrike &) const = default;
};

struct TowerDischarged
{
    int unitIndex{};
    bool operator==(const TowerDischarged &) const = default;
};

struct ShieldHit
{
    int unitIndex{};
    bool operator==(const ShieldHit &) const = default;
};

struct ArmourHit
{
    int unitIndex{};
    bool operator==(const ArmourHit &) const = default;
};

struct BlastLanded
{
    const Weapon * weapon{};
    bool operator==(const BlastLanded &) const = default;
};

struct MemberLost
{
    int unitIndex{};
    bool operator==(const MemberLost &) const = default;
};

struct UnitCrashed
{
    int unitIndex{};
    bool operator==(const UnitCrashed &) const = default;
};

struct ShieldHeld
{
    int unitIndex{};
    bool operator==(const ShieldHeld &) const = default;
};

struct ForceFieldLost
{
    int unitIndex{};
    bool operator==(const ForceFieldLost &) const = default;
};

struct HullDamaged
{
    int unitIndex{};
    bool operator==(const HullDamaged &) const = default;
};

struct PartDestroyed
{
    int unitIndex{};
    int channel{};
    bool operator==(const PartDestroyed &) const = default;
};

struct BikeDestroyed
{
    int x{};
    int y{};
    bool operator==(const BikeDestroyed &) const = default;
};

struct VehicleWrecked
{
    int unitIndex{};
    int fallenIndex{};
    bool operator==(const VehicleWrecked &) const = default;
};

struct WreckIgnited
{
    int fallenIndex{};
    bool operator==(const WreckIgnited &) const = default;
};

struct VehicleSwallowed
{
    int unitIndex{};
    bool operator==(const VehicleSwallowed &) const = default;
};

struct StructureCollapsed
{
    const Structure * structure{};
    bool operator==(const StructureCollapsed &) const = default;
};

struct OccupantsCrushed
{
    bool operator==(const OccupantsCrushed &) const = default;
};

struct SmokeTrailed
{
    int sheet{};
    int direction{};
    int x{};
    int y{};
    int height{};
    bool operator==(const SmokeTrailed &) const = default;
};

struct BlastSpread
{
    int x{};
    int y{};
    int frame{};
    bool operator==(const BlastSpread &) const = default;
};

// Something worth watching happens at this unit.
struct UnitActed
{
    int unitIndex{};
    bool atTarget{};
    bool operator==(const UnitActed &) const = default;
};

struct CellActed
{
    Position cell;
    bool operator==(const CellActed & other) const { return (cell.x == other.cell.x) && (cell.y == other.cell.y); }
};

struct CraterChanged
{
    int structureIndex{};
    bool operator==(const CraterChanged &) const = default;
};

struct TerrainChanged
{
    bool operator==(const TerrainChanged &) const = default;
};

struct ChargeOrdered
{
    int unitIndex{};
    bool operator==(const ChargeOrdered &) const = default;
};

struct MovePlanned
{
    int unitIndex{};
    bool operator==(const MovePlanned &) const = default;
};

// The unit has started the first step of a new order.
struct FirstStepTaken
{
    int unitIndex{};
    bool leading{};
    bool operator==(const FirstStepTaken &) const = default;
};

struct RangeRefreshed
{
    bool changed{};
    bool operator==(const RangeRefreshed &) const = default;
};

struct MoveOrdered
{
    int direction{};
    bool operator==(const MoveOrdered &) const = default;
};

struct MoveUndone
{
    int unitIndex{};
    Position from;
    bool operator==(const MoveUndone & other) const
    {
        return (unitIndex == other.unitIndex) && (from.x == other.from.x) && (from.y == other.from.y);
    }
};

struct AltitudeChanged
{
    int unitIndex{};
    int change{};
    bool operator==(const AltitudeChanged &) const = default;
};

struct SquadRotated
{
    int dx{};
    int dy{};
    bool operator==(const SquadRotated &) const = default;
};

struct StepFinished
{
    int unitIndex{};
    bool operator==(const StepFinished &) const = default;
};

struct RotatedInPlace
{
    bool operator==(const RotatedInPlace &) const = default;
};

struct AttackStarted
{
    int unitIndex{};
    bool operator==(const AttackStarted &) const = default;
};

struct AttackPending
{
    bool operator==(const AttackPending &) const = default;
};

struct TargetMissing
{
    bool operator==(const TargetMissing &) const = default;
};

struct PanelChanged
{
    bool operator==(const PanelChanged &) const = default;
};

struct OrdersChanged
{
    bool operator==(const OrdersChanged &) const = default;
};

struct ObjectiveTaken
{
    int objective{};
    bool operator==(const ObjectiveTaken &) const = default;
};

struct ScoresSettled
{
    bool operator==(const ScoresSettled &) const = default;
};

struct DigInStarted
{
    int unitIndex{};
    bool operator==(const DigInStarted &) const = default;
};

struct CoverLeft
{
    int unitIndex{};
    bool operator==(const CoverLeft &) const = default;
};

// The site names the rule that let the unit act or lost it.
// The unit had no target and found one by itself.
struct TargetFound
{
    int unitIndex{};
    bool operator==(const TargetFound &) const = default;
};

struct SelectionLeft
{
    bool operator==(const SelectionLeft &) const = default;
};

// The rules chose the next unit.
struct UnitSelected
{
    int unitIndex{};
    bool operator==(const UnitSelected &) const = default;
};

// The aircraft has left. This unit is selected again.
struct StrikeEnded
{
    int unitIndex{};
    bool operator==(const StrikeEnded &) const = default;
};

// Units that are still walking finish their step.
struct MoveInterrupted
{
    bool walking{};
    bool operator==(const MoveInterrupted &) const = default;
};

// The view waits at a tile until a shot lands there.
struct ImpactAwaited
{
    Position tile{};
    bool operator==(const ImpactAwaited & other) const { return (tile.x == other.tile.x) && (tile.y == other.tile.y); }
};

struct TurnEnding
{
    bool operator==(const TurnEnding &) const = default;
};

struct AiDecides
{
    bool operator==(const AiDecides &) const = default;
};

// Blocked if the viewer can no longer give orders.
struct RoundStarted
{
    bool blocked{};
    bool operator==(const RoundStarted &) const = default;
};

struct TurnAnnounced
{
    bool operator==(const TurnAnnounced &) const = default;
};

struct TurnStarted
{
    bool operator==(const TurnStarted &) const = default;
};

// The battle goes on after a prompt.
struct TurnPassed
{
    bool operator==(const TurnPassed &) const = default;
};

struct AutosaveDue
{
    bool operator==(const AutosaveDue &) const = default;
};

struct BattleDecided
{
    std::optional<int> winner; // Empty after a draw.
    bool operator==(const BattleDecided &) const = default;
};

struct ReviewEnded
{
    bool operator==(const ReviewEnded &) const = default;
};

struct ActionTraced
{
    std::string_view site;
    int unitIndex{};
    bool operator==(const ActionTraced &) const = default;
};

struct RouteTraced
{
    std::string_view site;
    int unitIndex{};
    int x{};
    int y{};
    bool operator==(const RouteTraced &) const = default;
};

// The models of a unit take new places on its tile.
struct ModelsPlaced
{
    int unitIndex{};
    bool operator==(const ModelsPlaced &) const = default;
};

// A squad arrives where nobody can see it.
struct SquadSnapped
{
    int unitIndex{};
    bool followersWereDugIn{};
    std::array<std::array<int8_t, 2>, board::squadMembers> previousPlaces{};
    bool operator==(const SquadSnapped &) const = default;
};

struct ArrivedUnseen
{
    int unitIndex{};
    bool operator==(const ArrivedUnseen &) const = default;
};

struct TileEntered
{
    int unitIndex{};
    bool operator==(const TileEntered &) const = default;
};

// The leader stops halfway, on this frame of the walk.
struct LeaderStopped
{
    int unitIndex{};
    int frame{};
    bool operator==(const LeaderStopped &) const = default;
};

// The leader still waits for the others.
struct LeaderWaited
{
    int unitIndex{};
    bool operator==(const LeaderWaited &) const = default;
};

// Each model adds its own delay to every frame.
struct RecoilStarted
{
    int unitIndex{};
    int durationMs{};
    int frames{};
    bool operator==(const RecoilStarted &) const = default;
};

struct ModelFell
{
    int unitIndex{};
    int member{};
    int fallenIndex{};
    bool operator==(const ModelFell &) const = default;
};

struct ChannelDamaged
{
    int unitIndex{};
    bool operator==(const ChannelDamaged &) const = default;
};

struct AircraftLaunched
{
    int unitIndex{};
    bool operator==(const AircraftLaunched &) const = default;
};

// It is off the map at once, but still seen leaving.
struct AircraftRecalled
{
    int unitIndex{};
    int x{};
    int ground{};
    int distance{};
    bool operator==(const AircraftRecalled &) const = default;
};

} // namespace battle_event

using Event = std::variant<battle_event::MotionStarted,
                           battle_event::MotionStopped,
                           battle_event::ShotFired,
                           battle_event::CloseCombatStrike,
                           battle_event::TowerDischarged,
                           battle_event::ShieldHit,
                           battle_event::ArmourHit,
                           battle_event::BlastLanded,
                           battle_event::MemberLost,
                           battle_event::UnitCrashed,
                           battle_event::ShieldHeld,
                           battle_event::ForceFieldLost,
                           battle_event::HullDamaged,
                           battle_event::PartDestroyed,
                           battle_event::BikeDestroyed,
                           battle_event::VehicleWrecked,
                           battle_event::WreckIgnited,
                           battle_event::VehicleSwallowed,
                           battle_event::StructureCollapsed,
                           battle_event::OccupantsCrushed,
                           battle_event::SmokeTrailed,
                           battle_event::BlastSpread,
                           battle_event::UnitActed,
                           battle_event::CellActed,
                           battle_event::CraterChanged,
                           battle_event::TerrainChanged,
                           battle_event::ChargeOrdered,
                           battle_event::MovePlanned,
                           battle_event::FirstStepTaken,
                           battle_event::RangeRefreshed,
                           battle_event::MoveOrdered,
                           battle_event::MoveUndone,
                           battle_event::AltitudeChanged,
                           battle_event::SquadRotated,
                           battle_event::StepFinished,
                           battle_event::RotatedInPlace,
                           battle_event::AttackStarted,
                           battle_event::AttackPending,
                           battle_event::TargetMissing,
                           battle_event::PanelChanged,
                           battle_event::OrdersChanged,
                           battle_event::ObjectiveTaken,
                           battle_event::ScoresSettled,
                           battle_event::DigInStarted,
                           battle_event::CoverLeft,
                           battle_event::TargetFound,
                           battle_event::SelectionLeft,
                           battle_event::UnitSelected,
                           battle_event::StrikeEnded,
                           battle_event::MoveInterrupted,
                           battle_event::ImpactAwaited,
                           battle_event::TurnEnding,
                           battle_event::AiDecides,
                           battle_event::RoundStarted,
                           battle_event::TurnAnnounced,
                           battle_event::TurnStarted,
                           battle_event::TurnPassed,
                           battle_event::AutosaveDue,
                           battle_event::BattleDecided,
                           battle_event::ReviewEnded,
                           battle_event::ActionTraced,
                           battle_event::RouteTraced,
                           battle_event::ModelsPlaced,
                           battle_event::SquadSnapped,
                           battle_event::ArrivedUnseen,
                           battle_event::TileEntered,
                           battle_event::LeaderStopped,
                           battle_event::LeaderWaited,
                           battle_event::RecoilStarted,
                           battle_event::ModelFell,
                           battle_event::ChannelDamaged,
                           battle_event::AircraftLaunched,
                           battle_event::AircraftRecalled>;

// Handle each event at once: a listener may draw from the random stream the rules share.
using EventListener = std::function<void(const Event &)>;

class EventSink
{
public:
    void add(EventListener listener) { listeners_.push_back(std::move(listener)); }

    void operator()(const Event & event) const
    {
        for (const EventListener & listener : listeners_)
        {
            listener(event);
        }
    }

private:
    std::vector<EventListener> listeners_;
};
