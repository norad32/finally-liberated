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

struct Building;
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

struct CloseCombatHit
{
    int unitIndex{};
    const Weapon * weapon{};
    bool operator==(const CloseCombatHit &) const = default;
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

struct SquadMemberLost
{
    int unitIndex{};
    bool operator==(const SquadMemberLost &) const = default;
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

struct DeflectorShieldLost
{
    int unitIndex{};
    bool operator==(const DeflectorShieldLost &) const = default;
};

struct HullDamaged
{
    int unitIndex{};
    bool operator==(const HullDamaged &) const = default;
};

struct PartDestroyed
{
    int unitIndex{};
    int systemIndex{};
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
    int lossIndex{};
    bool operator==(const VehicleWrecked &) const = default;
};

struct WreckIgnited
{
    int lossIndex{};
    bool operator==(const WreckIgnited &) const = default;
};

struct VehicleSwallowed
{
    int unitIndex{};
    bool operator==(const VehicleSwallowed &) const = default;
};

struct BuildingCollapsed
{
    const Building * building{};
    bool operator==(const BuildingCollapsed &) const = default;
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

struct UnitActed
{
    int unitIndex{};
    bool atTarget{};
    bool operator==(const UnitActed &) const = default;
};

struct LocationActed
{
    Position location;
    bool operator==(const LocationActed & other) const
    {
        return (location.x == other.location.x) && (location.y == other.location.y);
    }
};

struct CraterChanged
{
    int buildingIndex{};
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
    int facing{};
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

struct EntrenchStarted
{
    int unitIndex{};
    bool operator==(const EntrenchStarted &) const = default;
};

struct Unentrenched
{
    int unitIndex{};
    bool operator==(const Unentrenched &) const = default;
};

struct TargetFound
{
    int unitIndex{};
    bool operator==(const TargetFound &) const = default;
};

struct SelectionLeft
{
    bool operator==(const SelectionLeft &) const = default;
};

struct UnitSelected
{
    int unitIndex{};
    bool operator==(const UnitSelected &) const = default;
};

struct AirStrikeEnded
{
    int unitIndex{};
    bool operator==(const AirStrikeEnded &) const = default;
};

struct MoveInterrupted
{
    bool walking{};
    bool operator==(const MoveInterrupted &) const = default;
};

struct ImpactAwaited
{
    Position tile{};
    bool operator==(const ImpactAwaited & other) const { return (tile.x == other.tile.x) && (tile.y == other.tile.y); }
};

struct PhaseEnding
{
    bool operator==(const PhaseEnding &) const = default;
};

struct AiDecides
{
    bool operator==(const AiDecides &) const = default;
};

struct ReviewCursorRequested
{
    bool blocked{};
    bool operator==(const ReviewCursorRequested &) const = default;
};

struct PhaseAnnounced
{
    bool operator==(const PhaseAnnounced &) const = default;
};

struct PhaseStarted
{
    bool operator==(const PhaseStarted &) const = default;
};

struct PhasePassed
{
    bool operator==(const PhasePassed &) const = default;
};

struct AutosaveDue
{
    bool operator==(const AutosaveDue &) const = default;
};

struct BattleDecided
{
    std::optional<int> winner;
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

struct SquadMembersPlaced
{
    int unitIndex{};
    bool operator==(const SquadMembersPlaced &) const = default;
};

struct SquadSnapped
{
    int unitIndex{};
    bool squadMembersWereEntrenched{};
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

struct SquadLeaderStopped
{
    int unitIndex{};
    int frame{};
    bool operator==(const SquadLeaderStopped &) const = default;
};

struct SquadLeaderWaited
{
    int unitIndex{};
    bool operator==(const SquadLeaderWaited &) const = default;
};

struct RecoilStarted
{
    int unitIndex{};
    int durationMs{};
    int frames{};
    bool operator==(const RecoilStarted &) const = default;
};

struct SquadMemberFell
{
    int unitIndex{};
    int squadMember{};
    int lossIndex{};
    bool operator==(const SquadMemberFell &) const = default;
};

struct SystemDamaged
{
    int unitIndex{};
    bool operator==(const SystemDamaged &) const = default;
};

struct FlyerLaunched
{
    int unitIndex{};
    bool operator==(const FlyerLaunched &) const = default;
};

// It is off the map at once, but still seen leaving.
struct FlyerRecalled
{
    int unitIndex{};
    int x{};
    int ground{};
    int distance{};
    bool operator==(const FlyerRecalled &) const = default;
};

} // namespace battle_event

using Event = std::variant<battle_event::MotionStarted,
                           battle_event::MotionStopped,
                           battle_event::ShotFired,
                           battle_event::CloseCombatHit,
                           battle_event::TowerDischarged,
                           battle_event::ShieldHit,
                           battle_event::ArmourHit,
                           battle_event::BlastLanded,
                           battle_event::SquadMemberLost,
                           battle_event::UnitCrashed,
                           battle_event::ShieldHeld,
                           battle_event::DeflectorShieldLost,
                           battle_event::HullDamaged,
                           battle_event::PartDestroyed,
                           battle_event::BikeDestroyed,
                           battle_event::VehicleWrecked,
                           battle_event::WreckIgnited,
                           battle_event::VehicleSwallowed,
                           battle_event::BuildingCollapsed,
                           battle_event::OccupantsCrushed,
                           battle_event::SmokeTrailed,
                           battle_event::BlastSpread,
                           battle_event::UnitActed,
                           battle_event::LocationActed,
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
                           battle_event::EntrenchStarted,
                           battle_event::Unentrenched,
                           battle_event::TargetFound,
                           battle_event::SelectionLeft,
                           battle_event::UnitSelected,
                           battle_event::AirStrikeEnded,
                           battle_event::MoveInterrupted,
                           battle_event::ImpactAwaited,
                           battle_event::PhaseEnding,
                           battle_event::AiDecides,
                           battle_event::ReviewCursorRequested,
                           battle_event::PhaseAnnounced,
                           battle_event::PhaseStarted,
                           battle_event::PhasePassed,
                           battle_event::AutosaveDue,
                           battle_event::BattleDecided,
                           battle_event::ReviewEnded,
                           battle_event::ActionTraced,
                           battle_event::RouteTraced,
                           battle_event::SquadMembersPlaced,
                           battle_event::SquadSnapped,
                           battle_event::ArrivedUnseen,
                           battle_event::TileEntered,
                           battle_event::SquadLeaderStopped,
                           battle_event::SquadLeaderWaited,
                           battle_event::RecoilStarted,
                           battle_event::SquadMemberFell,
                           battle_event::SystemDamaged,
                           battle_event::FlyerLaunched,
                           battle_event::FlyerRecalled>;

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
