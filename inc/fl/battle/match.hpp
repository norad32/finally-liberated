#pragma once

#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/deployment_zones.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/search.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

// Flags stored in the version-1090 session header.
namespace match_flag
{

inline constexpr uint32_t opening = 1U;
inline constexpr uint32_t quickBattle = 2U;
inline constexpr uint32_t tacticalSave = 4U;
inline constexpr uint32_t deployment = 8U;
inline constexpr uint32_t tutorial = 0x80U;
inline constexpr uint32_t defense = 0x40U;

} // namespace match_flag

// The state of a battle that ends with it.
struct BattleState
{
    int difficulty{};
    uint32_t flags{};
    int count{};
    int round{};
    int action_mode{};
    int turn{};
    int owner{};
    std::array<int, map_limits::objectiveSlots> objective_owner{};
    Armies armies = imperialVersusOrk();
    int army_count{2};
    std::unique_ptr<Battle> battle;
    SearchWorkspace search;
    bool restored{};
    int review{};
    int scenario{};
    int enemy_region{};
    int force_count{};
    Region skirmish{};
    int placement_progress{};
    std::array<Unit, game_limits::maxUnits> units;
    std::array<UnitView, game_limits::maxUnits> unitViews;
    Map map;
    DeploymentZones zones{};
    int selected{};
    int formation_width{};
    bool moveInFormation{};

    // The compact tactical order uses signed indices with -1 for no unit.
    // Callers pass a member of this session's fixed unit array.
    [[nodiscard]] int unitIndex(const Unit * unit) const noexcept
    {
        static_assert(game_limits::maxUnits <= INT32_MAX);
        return static_cast<int>(unit - units.data());
    }

    // The units in use, in tactical order.
    [[nodiscard]] std::span<Unit> allUnits() noexcept { return std::span{units}.first(static_cast<size_t>(count)); }
    [[nodiscard]] std::span<const Unit> allUnits() const noexcept { return std::span{units}.first(static_cast<size_t>(count)); }

    [[nodiscard]] UnitRating & ratingOf(const Unit & unit) { return search.ratings.at(unitIndex(&unit)); }
    [[nodiscard]] UnitView & viewOf(const Unit & unit) { return unitViews.at(unitIndex(&unit)); }
    [[nodiscard]] const UnitView & viewOf(const Unit & unit) const { return unitViews.at(unitIndex(&unit)); }
};

/* Discarding a local Quick Battle leaves these tables owned by the menu until the next
   session or shutdown. */
struct RegionTable
{
    Asset region_file;
    int region_count{};
    std::array<Region, map_limits::regionCount> regions{};
    std::array<char, record_size::titleBytes> regiment{};
};

// All the state the rules use.
struct MatchState : RegionTable, BattleState // NOLINT(misc-multiple-inheritance) reset separately
{
};

inline const Region * battleRegion(const MatchState * match)
{
    return ((match->flags & match_flag::quickBattle) != 0) ? &match->skirmish : &match->regions.at(match->enemy_region);
}
