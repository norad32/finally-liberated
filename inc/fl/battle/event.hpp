#pragma once

#include "fl/battle/grid.hpp"
#include <functional>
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

struct FieldLost
{
    int unitIndex{};
    bool operator==(const FieldLost &) const = default;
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

struct TerrainChanged
{
    bool operator==(const TerrainChanged &) const = default;
};

} // namespace battle_event

using Event = std::variant<battle_event::MotionStarted,
                           battle_event::MotionStopped,
                           battle_event::ShotFired,
                           battle_event::ShieldHit,
                           battle_event::ArmourHit,
                           battle_event::BlastLanded,
                           battle_event::MemberLost,
                           battle_event::UnitCrashed,
                           battle_event::ShieldHeld,
                           battle_event::FieldLost,
                           battle_event::HullDamaged,
                           battle_event::PartDestroyed,
                           battle_event::VehicleWrecked,
                           battle_event::WreckIgnited,
                           battle_event::VehicleSwallowed,
                           battle_event::StructureCollapsed,
                           battle_event::OccupantsCrushed,
                           battle_event::SmokeTrailed,
                           battle_event::BlastSpread,
                           battle_event::UnitActed,
                           battle_event::CellActed,
                           battle_event::TerrainChanged>;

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
