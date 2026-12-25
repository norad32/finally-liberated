#pragma once

#include "fl/battle.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/render/sprites.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include "fl/ui/button.hpp"
#include "fl/ui/controls.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <vector>

struct DetachmentCard;

namespace game_limits
{

inline constexpr size_t campaignPathBytes = 260;
inline constexpr size_t commanderBytes = 16;
inline constexpr size_t departureSlots = 16;
inline constexpr size_t deploymentControls = 18;
inline constexpr size_t detachmentBytes = regiment_field::detachmentBytes;
inline constexpr size_t forceSlots = 16;
inline constexpr size_t reserveEntries = 1000;
inline constexpr size_t unlockBytes = 2000;

} // namespace game_limits

struct PlayerRoster
{
    std::array<std::array<char, record_size::rosterNameBytes>, map_limits::detachmentSlots> names;
    std::array<std::array<uint8_t, map_limits::leaderBytes>, 4> leader;
    uint8_t mask;
    uint8_t current_company;
    std::array<uint8_t, 4> current_slot;
    std::array<uint8_t, 4> next_serial;
    std::array<uint8_t, map_limits::detachmentSlots> serial;
    uint8_t region;
    std::array<uint8_t, map_limits::detachmentSlots> tail;
    std::array<uint8_t, map_limits::detachmentSlots> experience;
    std::array<uint8_t, map_limits::detachmentSlots> strength;
    std::array<uint8_t, map_limits::detachmentSlots> status;
    std::array<uint8_t, map_limits::detachmentSlots> understrength;
    std::array<uint32_t, map_limits::detachmentSlots> live;
    int budget;
};

// Labels have variable lengths. Keep the original header, including
// opaque bytes, even when a company changes regiment or slot.
struct CompanyRecord
{
    std::vector<uint8_t> bytes;
    size_t header{};
};

/* Strategic reserve order is independent of the tactical player table
   and each region's arrival-ordered chain of map markers. */
struct CampaignForce
{
    Reader source;
    std::array<CompanyRecord, 4> originals;
    PlayerRoster roster;
    std::array<char, record_size::titleBytes> name;
    std::array<std::array<std::array<char, record_size::titleBytes>, 2>, 4> labels;
    int actions;
    int companies;
    std::array<int, map_limits::detachmentSlots> slots;
    std::array<uint8_t, map_limits::detachmentSlots> company;
    std::array<const DetachmentCard *, map_limits::detachmentSlots> cards;
};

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
    int edgeTicks{};
    bool pointerOnMap{};
    bool loadingTransport{};
    bool placingObjective{};
    int difficulty{};
    int budget{};
    int side{};
    uint32_t flags{};
    int points{};
    int enemy_points{};
    int count{};
    int round{};
    int action_mode{};
    int saved_bank{};
    int turn{};
    int owner{};
    std::array<int, map_limits::objectiveSlots> objective_owner{};
    std::array<int, 4> faction{};
    std::array<int, 4> companies{};
    std::array<std::array<uint32_t, map_limits::detachmentSlots>, 2> detachmentFlags{};
    std::array<std::array<uint8_t, map_limits::detachmentSlots>, 2> vacancies{};
    std::array<std::array<int16_t, map_limits::detachmentSlots>, 2> baseline{};
    std::array<std::array<int16_t, map_limits::detachmentSlots>, 2> losses{};
    std::unique_ptr<Battle> battle;
    std::unique_ptr<StrategicMap> strategicMap;
    uint32_t scenes_seen{};
    uint32_t scenes_requested{};
    std::array<uint8_t, game_limits::unlockBytes> unlocks{};
    uint8_t stage{};
    std::array<uint8_t, 3> targets{};
    uint8_t substep{};
    bool victory{};
    bool no_leader{};
    // The roster uses one-based slots within each company, unlike the compact detachment index.
    std::array<int, map_limits::detachmentSlots> localDetachmentSlot{};
    std::array<const DetachmentCard *, map_limits::detachmentSlots> local{};
    std::array<const DetachmentCard *, map_limits::detachmentSlots> opponent{};
    std::array<std::array<Position, map_limits::detachmentSlots>, 2> anchors{};
    std::array<std::array<char, game_limits::commanderBytes>, 2> commander{};
    std::array<std::array<char, record_size::titleBytes>, 2> company{};
    std::array<uint8_t, map_limits::leaderBytes> company_leader{};
    Reader saved_session{};
    Reader saved_army{};
    Reader second_army{};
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
    struct
    {
        Button done;
        Bitmap background;
        Bitmap banner;
        std::array<char, game_limits::labelBytes> title{};
        std::array<std::array<char, game_limits::labelBytes>, 2> players{};
        std::array<char, game_limits::labelBytes> reward_title{};
        std::array<std::array<char, game_limits::labelBytes>, 4> reward_leader{};
        Regiment reward{};
        std::array<std::array<std::array<char, record_size::titleBytes>, 2>, 4> labels{};
        std::array<int, 4> rows{};
        int count{};
        std::array<int, map_limits::detachmentSlots> lost{};
        std::array<int, map_limits::detachmentSlots> rank{};
        int track{};
        int selected{};
        int first{};
    } report;
    std::array<PlayerRoster, 2> roster{};
    int scenario{};
    int enemy_region{};
    int enemy_budget{};
    int zone_facing{};
    std::array<std::array<uint8_t, map_limits::detachmentSlots>, 4> detachmentCompany{};
    std::array<uint8_t, map_limits::detachmentSlots> enemyDetachmentSlot{};
    std::array<char, record_size::mapPathBytes> quick_map{};
    bool hotseat{};
    Region skirmish{};
    int placement_progress{};
    Timer overview_timer;
    Timer deploy_timer;
    bool painted{};
    bool show_hint{};
    std::array<Unit, game_limits::maxUnits> units;
    Map map;
    Bitmap announcement;
    Bitmap setup;
    Bitmap wallpaper;
    Bitmap first_wallpaper;
    std::array<char, game_limits::messageBytes> caption{};
    int left{};
    int top{};
    int zoom{};
    Rect zone{};
    int selected{};
    int direction{};
    int formation_width{};
    bool moveInFormation{};
    int first_row{};
    int compass_front{};
    std::array<Button, game_limits::deploymentControls> controls;
    Asset small_font;
    Asset messages;
    Bitmap scroll;
    Bitmap pointers;
    int pointer{};
    std::list<Page> pages;
    storage::Buffer<SpritePixel> overlay;
    std::array<bool, game_limits::fieldHeight> active_rows{};
    storage::Buffer<uint16_t> color;
    storage::Buffer<uint8_t> depth;
    std::list<DeploymentArt> sheets;
    struct Departure
    {
        Position at;
        int unitIndex;
        int age;
    };
    std::array<Departure, game_limits::departureSlots> departures{};
    int departures_count{};
    std::array<char, game_limits::messageBytes> leave{};
};

struct Session : MatchState
{
    /* Discarding a local Quick Battle leaves these tables owned by the menu until the next
       session or shutdown. */
    Asset region_file;
    int region_count{};
    std::array<Region, map_limits::regionCount> regions{};
    std::array<char, record_size::titleBytes> regiment{};

    // The compact tactical order uses signed indices with -1 for no unit.
    // Callers pass a member of this session's fixed unit array.
    [[nodiscard]] int unitIndex(const Unit * unit) const noexcept
    {
        static_assert(game_limits::maxUnits <= INT32_MAX);
        return static_cast<int>(unit - units.data());
    }

    void reset(bool retainRegions) noexcept
    {
        // Construct in place: a match is too large for a stack temporary.
        auto * match = static_cast<MatchState *>(this);
        std::destroy_at(match);
        std::construct_at(match);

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
