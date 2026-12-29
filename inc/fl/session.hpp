#pragma once

#include "fl/battle/battlefield.hpp" // IWYU pragma: export
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle_view/unit_view.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/regiments.hpp" // IWYU pragma: export
#include "fl/campaign/strategic_map.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/runtime.hpp"
#include "fl/ui/battle_screen.hpp"
#include "fl/ui/battle_view.hpp"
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
inline constexpr size_t detachmentBytes = regiment_record::detachmentBytes;
inline constexpr size_t campaignRegimentSlots = 16;
inline constexpr size_t transferListEntries = 1000;
inline constexpr size_t unlockBytes = 2000;

} // namespace game_limits

/* An empty, initialised list still belongs to the session. */
struct TransferList
{
    bool initialised;
    std::vector<CompanyRecord> records;
};

/* Loose detachments can outlive their regiment. Keep packed records in transfer order,
   including opaque bytes. */
struct DetachmentList
{
    bool initialised;
    unsigned count;
    std::array<std::array<uint8_t, game_limits::detachmentBytes>, game_limits::transferListEntries> records;
};

struct CampaignState
{
    int resourcePoints{};
    int armyType{};
    int saved_bank{};
    std::unique_ptr<StrategicMap> strategicMap;
    uint32_t scenes_seen{};
    uint32_t scenes_requested{};
    std::array<uint8_t, game_limits::unlockBytes> unlocks{};
    uint8_t campaignTurn{};
    std::array<uint8_t, 3> targets{};
    uint8_t substep{};
    bool victory{};
    bool noCompanyCommander{};
    std::array<std::array<char, record_size::titleBytes>, 2> company{};
    std::array<uint8_t, map_limits::companyCommanderBytes> companyCommander{};
    std::vector<uint8_t> savedProgress; // As in the save it came from.
    std::vector<uint8_t> awarded_army;
    TransferList transferList{};
    DetachmentList transferDetachments{};
    std::array<char, game_limits::campaignPathBytes> campaign_path{};
    std::array<CampaignRegiment, game_limits::campaignRegimentSlots> campaignRegiments{};
    int campaignRegimentIndex{};
    int last_pending{};
    std::array<char, record_size::mapPathBytes> quick_battle_map{};
    storage::Buffer<uint8_t> usedNames; // Detachment commanders can't serve in two armies.
};

// What the screen shows of a battle.
struct ScreenState
{
    std::array<UnitView, game_limits::maxUnits> unitViews;
    std::unique_ptr<BattleView> battleView = std::make_unique<BattleView>();
    Timer corner_map_timer;
    Timer deploy_timer;
    bool painted{};
    bool show_hint{};
    bool resumed_loop{};
    int left{};
    int top{};
    int zoom{};
    int deploymentFacing{};
    int cursor{};

    struct Departure
    {
        Position at;
        int unitIndex;
        int age;
    };
    std::array<Departure, game_limits::departureSlots> departures{};
    int departures_count{};
};

struct Session : Battlefield, CampaignState, ScreenState // NOLINT(misc-multiple-inheritance) reset separately
{
    BattleScreen view;

    [[nodiscard]] UnitView & viewOf(const Unit & unit) { return unitViews.at(unitIndex(unit)); }
    [[nodiscard]] const UnitView & viewOf(const Unit & unit) const { return unitViews.at(unitIndex(unit)); }

    // Starts over in place: a session is too large for a stack temporary. A part can lie in the
    // padding of the one before it, so all of them are destroyed before the first is constructed.
    void reset(bool retainRegions) noexcept
    {
        BattleState & battleState = *this;
        CampaignState & campaign = *this;
        ScreenState & screen = *this;
        std::destroy_at(&view);
        std::destroy_at(&screen);
        std::destroy_at(&campaign);
        std::destroy_at(&battleState);
        std::construct_at(&battleState);
        std::construct_at(&campaign);
        std::construct_at(&screen);
        std::construct_at(&view);

        if (!retainRegions)
        {
            regionCount = 0;

            for (Region & region : regions)
            {
                region = {};
            }

            std::ranges::fill(regiment, '\0');
        }
    }
};
