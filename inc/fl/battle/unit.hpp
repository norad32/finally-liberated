#pragma once

#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

struct UnitType;
struct Weapon;

namespace game_limits
{

inline constexpr size_t routeSegments = 8;
inline constexpr size_t spritePages = 10;
inline constexpr size_t squadMembers = board::squadMembers;
inline constexpr size_t maxUnits = armySlots * map_limits::detachmentSlots * record_size::unitsPerCard;

} // namespace game_limits

struct Run
{
    uint8_t length;
    uint8_t direction;
};

struct Route
{
    std::array<Run, game_limits::routeSegments> runs;
    int count;
    int elapsed;
    int heading;
    int frame;
    int drive_bank;
    Position goal;
    Position next;
    bool active;
    bool turning;
    bool inPlace;
    bool resume;
    bool finishing;
    bool charging;
    bool independent;
};

struct Undo
{
    Position position;
    int movement;
    int uses;
    uint32_t flags;
    bool valid;
};

// One animated member of a squad, not an independently selectable unit.
struct Member
{
    int x;
    int y;
    int goal_x;
    int goal_y;
    int end_x;
    int end_y;
    int action;
    int frame;
    int delay;
    int wait;
    bool walking;
};

// IDs survive changes to the compact tactical order. Only the save codec
// uses one-based links: unit zero is distinct from an absent passenger link.
enum class UnitId : uint32_t
{
};

namespace unit_flag
{

inline constexpr uint32_t lineOfSightMask = 0xfU; // One bit per army with a line of sight to the unit.
inline constexpr uint32_t retreating = 0x10U;
inline constexpr uint32_t footprintPending = 0x20U;
inline constexpr uint32_t withdrawing = 0x80U; // A retreating unit that still has to move this turn.
inline constexpr uint32_t squad = 0x200U;
inline constexpr uint32_t shielded = 0x400U;
inline constexpr uint32_t titan = 0x800U;
inline constexpr uint32_t aircraft = 0x1000U;
inline constexpr uint32_t inTransit = 0x2000U;
inline constexpr uint32_t moveOrFire = 0x10000U;
inline constexpr uint32_t fireAndMove = 0x20000U;
inline constexpr uint32_t inCloseCombat = 0x40000U;
inline constexpr uint32_t cargo = 0x80000U;
inline constexpr uint32_t embarked = 0x100000U;
inline constexpr uint32_t destroyed = 0x200000U;
inline constexpr uint32_t inactive = embarked | destroyed;
inline constexpr uint32_t strikeCraft = 0x400000U; // Stays set in flight. Parked craft are also marked as destroyed.
inline constexpr uint32_t acted = 0x800000U;
inline constexpr uint32_t thirdBankUsed = 0x10000000U;
inline constexpr uint32_t alternateBank = 0x20000000U;

} // namespace unit_flag

// Some bits mean something else for a whole detachment.
namespace detachment_flag
{

inline constexpr uint32_t empty = 0x40U;
inline constexpr uint32_t spent = 0x80U;
inline constexpr uint32_t parked = 0x200000U;

} // namespace detachment_flag

// Shares a word with the disabled weapons.
namespace drive_flag
{

inline constexpr uint32_t damaged = 0x4000U;
inline constexpr uint32_t destroyed = 0x8000U;

} // namespace drive_flag

// The detachment index is local to its side.
struct Unit
{
    const UnitType * unitType{};
    const struct DeploymentArt * sheet{};
    const struct UnitArt * art{};
    const struct UnitTiming * timing{};
    const Weapon * replacement{};
    std::array<const Weapon *, record_size::weaponSlots> mounted{};
    unsigned disabled_slots{};
    unsigned marked_slots{};
    unsigned damaged_channels{};
    int capacity{};
    int shields_down{};
    int damage{};
    std::array<int, record_size::weaponSlots> quantity{};
    uint8_t equipment_reserved{};
    std::array<int16_t, game_limits::spritePages> pages{};
    int altitude{};
    int flight_floor{};
    int flight_start{};
    int flight_delta{};
    int flight_delay{};
    Position position{};
    int side{};
    int detachment{};
    int movement{};
    int uses{};
    int snapFireShots{}; // Packed per-bank counters for the manual’s Opportunity Fire.
    int engagements{};
    int target{};
    int recoil{};
    int recoil_time{};
    Route route{};
    Undo undo{};
    UnitId id{};
    uint32_t flags{};
    int16_t formation_x{};
    int16_t formation_y{};
    std::array<int16_t, game_limits::squadMembers> squad_x{};
    std::array<int16_t, game_limits::squadMembers> squad_y{};
    int16_t second_half{};
    int16_t squad_pose{};
    int16_t squad_flags{};
    int16_t transportMovementBudget{};
    std::optional<UnitId> transportId;
    int passengerOrder{};
    int transfer_action{};
    int transfer_dx{};
    int transfer_dy{};
    bool embarked_pose{};
    // Extra milliseconds per animation step of each squad member. Zero marks a dead one.
    std::array<uint8_t, game_limits::squadMembers> memberDelays{};
    std::array<Member, game_limits::squadMembers> members{};
    bool arrived{};
    bool reserved{};
    bool stripped{};
    bool unplaced{}; // Has a provisional position but does not occupy it.
    bool digging{};
    bool dugIn{};
    bool recoil_pending{};
    bool recoil_began{}; // With this step.
    /* Parked strike craft share bit 0x200000 with casualties, but
       still belong to the detachment and take part in turn refresh. */
    bool unmarked_turn{};
    bool detached{};
    int recall_frame{};

    [[nodiscard]] bool isSquad() const { return (flags & unit_flag::squad) != 0U; }
    [[nodiscard]] bool isTitan() const { return (flags & unit_flag::titan) != 0U; }
    [[nodiscard]] bool isAircraft() const { return (flags & unit_flag::aircraft) != 0U; }
    [[nodiscard]] bool isActive() const { return (flags & unit_flag::inactive) == 0U; }     // On the map and not aboard.
    [[nodiscard]] bool isDestroyed() const { return (flags & unit_flag::destroyed) != 0U; } // Or a parked strike craft.
    [[nodiscard]] bool isAlive(size_t member) const { return memberDelays.at(member) != 0U; }
    // A model that dies on the move keeps its walking mark.
    [[nodiscard]] bool isWalking(size_t member) const
    {
        return members.at(member).walking && ((member == board::leader) || isAlive(member));
    }

    [[nodiscard]] bool isWalking() const { return areFollowersWalking() || isWalking(board::leader); }

    [[nodiscard]] bool areFollowersWalking() const
    {
        for (size_t member = 0; member < board::leader; member++)
        {
            if (isWalking(member))
            {
                return true;
            }
        }

        return false;
    }
};

// Session::owner of a battle that nobody watches.
inline constexpr int nobody = -1;

// The armies' lines of sight are found again when the unit or an enemy moves.
[[nodiscard]] inline bool hasLineOfSight(int side, const Unit & unit)
{
    return (side != nobody) && ((unit.flags & binary::bit(side)) != 0U);
}

[[nodiscard]] inline bool sameDetachment(const Unit & left, const Unit & right)
{
    return (left.side == right.side) && (left.detachment == right.detachment);
}
