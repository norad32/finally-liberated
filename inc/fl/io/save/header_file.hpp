#pragma once

#include "fl/io/record_size.hpp"
#include "fl/session.hpp"
#include <array>
#include <cstdint>

namespace save_io::header_file
{

struct SlotRecord
{
    std::array<char, record_size::titleBytes> title{};
    int32_t version{};
    uint32_t battle{};
    uint32_t scenario{};
    int32_t resourcePoints{};
    int32_t armyType{};
    uint32_t flags{};

    static void fields(auto & file, auto & saveSlotRecord)
    {
        file(saveSlotRecord.title,
             saveSlotRecord.version,
             saveSlotRecord.battle,
             saveSlotRecord.scenario,
             saveSlotRecord.resourcePoints,
             saveSlotRecord.armyType,
             saveSlotRecord.flags);
    }
};

struct CampaignRecord
{
    uint32_t scenesSeen{};
    uint32_t scenesRequested{};
    std::array<uint8_t, game_limits::unlockBytes> unlocks{};
    std::array<uint8_t, 3> targets{};
    uint16_t strength{};
    uint8_t campaignTurn{};
    uint8_t substep{};
    uint8_t victory{};
    uint8_t noCompanyCommander{};
    uint16_t unused{};
    std::array<char, game_limits::campaignPathBytes> map{};

    static void fields(auto & file, auto & campaign)
    {
        file(campaign.scenesSeen,
             campaign.scenesRequested,
             campaign.unlocks,
             campaign.targets,
             campaign.strength,
             campaign.campaignTurn,
             campaign.substep,
             campaign.victory,
             campaign.noCompanyCommander,
             campaign.unused,
             campaign.map);
    }
};

} // namespace save_io::header_file
