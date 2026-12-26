#pragma once

#include <functional>
#include <variant>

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

} // namespace battle_event

using Event = std::variant<battle_event::MotionStarted,
                           battle_event::MotionStopped,
                           battle_event::ShotFired,
                           battle_event::ShieldHit,
                           battle_event::ArmourHit,
                           battle_event::BlastLanded,
                           battle_event::MemberLost,
                           battle_event::UnitCrashed>;

// Handle each event at once: a listener may draw from the random stream the rules share.
using EventSink = std::function<void(const Event &)>;
