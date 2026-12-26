#pragma once

#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/deployment_zones.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/search.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/forces.hpp" // IWYU pragma: export
#include "fl/campaign/strategic_map.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/runtime.hpp"
#include "fl/ui/battle_view.hpp"
#include "fl/ui/match_view.hpp"
#include "fl/ui/unit_view.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

struct DetachmentCard;

namespace game_limits
{

inline constexpr size_t campaignPathBytes = 260;
inline constexpr size_t departureSlots = 16;
inline constexpr size_t detachmentBytes = regiment_field::detachmentBytes;
inline constexpr size_t forceSlots = 16;
inline constexpr size_t reserveEntries = 1000;
inline constexpr size_t unlockBytes = 2000;

} // namespace game_limits

/* An empty, initialized list still belongs to the session. */
struct ReserveList
{
    bool initialized;
    std::vector<CompanyRecord> records;
};

/* Loose detachments can outlive their regiment. Keep packed records in transfer order,
   including opaque bytes. */
struct DetachmentList
{
    bool initialized;
    unsigned count;
    std::array<std::array<uint8_t, game_limits::detachmentBytes>, game_limits::reserveEntries> records;
};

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

struct MatchState
{
    int difficulty{};
    int budget{};
    int side{};
    uint32_t flags{};
    int count{};
    int round{};
    int action_mode{};
    int saved_bank{};
    int turn{};
    int owner{};
    std::array<int, map_limits::objectiveSlots> objective_owner{};
    Armies armies = imperialVersusOrk();
    int army_count{2};
    std::unique_ptr<Battle> battle;
    SearchWorkspace search;
    std::unique_ptr<BattleView> battleView = std::make_unique<BattleView>();
    std::unique_ptr<StrategicMap> strategicMap;
    uint32_t scenes_seen{};
    uint32_t scenes_requested{};
    std::array<uint8_t, game_limits::unlockBytes> unlocks{};
    uint8_t stage{};
    std::array<uint8_t, 3> targets{};
    uint8_t substep{};
    bool victory{};
    bool no_leader{};
    std::array<std::array<char, record_size::titleBytes>, 2> company{};
    std::array<uint8_t, map_limits::leaderBytes> company_leader{};
    Reader saved_session{};
    Reader awarded_army{};
    ReserveList reserves{};
    DetachmentList reserve_detachments{};
    std::array<char, game_limits::campaignPathBytes> campaign_path{};
    std::array<CampaignForce, game_limits::forceSlots> forces{};
    int force_count{};
    int force_index{};
    bool restored{};
    bool resumed_loop{};
    int review{};
    int last_pending{};
    int scenario{};
    int enemy_region{};
    std::array<char, record_size::mapPathBytes> quick_map{};
    Region skirmish{};
    int placement_progress{};
    Timer overview_timer;
    Timer deploy_timer;
    bool painted{};
    bool show_hint{};
    std::array<Unit, game_limits::maxUnits> units;
    std::array<UnitView, game_limits::maxUnits> unitViews;
    Map map;
    storage::Buffer<uint8_t> usedNames; // Detachment leaders can't serve in two armies.
    int left{};
    int top{};
    int zoom{};
    DeploymentZones zones{};
    int selected{};
    int direction{};
    int formation_width{};
    bool moveInFormation{};
    int pointer{};
    struct Departure
    {
        Position at;
        int unitIndex;
        int age;
    };
    std::array<Departure, game_limits::departureSlots> departures{};
    int departures_count{};

    // The compact tactical order uses signed indices with -1 for no unit.
    // Callers pass a member of this session's fixed unit array.
    [[nodiscard]] int unitIndex(const Unit * unit) const noexcept
    {
        static_assert(game_limits::maxUnits <= INT32_MAX);
        return static_cast<int>(unit - units.data());
    }

    [[nodiscard]] UnitRating & ratingOf(const Unit & unit) { return search.ratings.at(unitIndex(&unit)); }
    [[nodiscard]] UnitView & viewOf(const Unit & unit) { return unitViews.at(unitIndex(&unit)); }
    [[nodiscard]] const UnitView & viewOf(const Unit & unit) const { return unitViews.at(unitIndex(&unit)); }
};

struct Session : MatchState
{
    /* Discarding a local Quick Battle leaves these tables owned by the menu until the next
       session or shutdown. */
    Asset region_file;
    int region_count{};
    std::array<Region, map_limits::regionCount> regions{};
    std::array<char, record_size::titleBytes> regiment{};
    MatchView view;

    void reset(bool retainRegions) noexcept
    {
        // Construct in place: a match is too large for a stack temporary.
        auto * match = static_cast<MatchState *>(this);
        std::destroy_at(match);
        std::construct_at(match);
        std::destroy_at(&view);
        std::construct_at(&view);

        if (!retainRegions)
        {
            region_file = {};
            region_count = 0;

            for (Region & region : regions)
            {
                region = {};
            }

            std::ranges::fill(regiment, '\0');
        }
    }
};

inline const Region * battleRegion(const Session * session)
{
    return ((session->flags & match_flag::quickBattle) != 0) ? &session->skirmish : &session->regions.at(session->enemy_region);
}
