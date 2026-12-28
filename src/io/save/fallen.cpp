#include "io/save/fallen.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/load_log.hpp"
#include <algorithm>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace save_io
{

std::vector<battle_file::LossRecord> captureLosses(const Battle & battle)
{
    std::vector<battle_file::LossRecord> records;

    for (int i = 0; i < battle.recordedCount; i++)
    {
        const Fallen & item = battle.fallen.at(battle.lossOrder.at(i));
        battle_file::LossRecord & record = records.emplace_back();
        record.column = item.cell.x;
        record.row = static_cast<int16_t>(item.cell.y);
        record.x = item.x;
        record.y = static_cast<int16_t>(item.y);
        record.unitType = item.key;
        record.frame = item.frame;
    }

    return records;
}

namespace
{

const UnitType * findFallenType(const Session & session, int key)
{
    for (const Army & army : std::span{session.armies}.first(session.armyCount))
    {
        for (const DetachmentCard * card : army.cards)
        {
            if (card == nullptr)
            {
                continue;
            }

            const auto types = std::span{card->unitTypes}.first(card->count);
            const auto type = std::ranges::find(types, key, &UnitType::key);

            if (type != types.end())
            {
                return *type;
            }
        }
    }

    return nullptr;
}

bool isWreckOnMap(const Map & map, const battle_file::LossRecord & record)
{
    constexpr unsigned wreckVariation = 0x1007U;

    return (mapCell(map, record.column, record.row) != nullptr) &&
           (binary::masked(record.frame, ~wreckVariation) == board::wreck) && (record.x < map.width * board::tilePixels) &&
           (record.y >= -map_limits::rowBias * board::tilePixels) && (record.y < map.height * board::tilePixels);
}

} // namespace

void restoreLosses(LoadLog & log, Session & session, std::span<const battle_file::LossRecord> records)
{
    Battle & battle = *session.battle;
    int count = 0;

    for (const auto & record : records)
    {
        const UnitType * type = findFallenType(session, record.unitType);

        if ((type == nullptr) || !isWreckOnMap(session.map, record) || std::cmp_equal(count, battle.fallen.size()))
        {
            log.repair("no wreck of unit type {} at {}, {}", record.unitType, record.column, record.row);
            continue;
        }

        // Only infantry has figures that died dug in.
        const bool infantry = (type->flags & unit_type_flag::classMask) == unit_type_flag::infantry;
        const unsigned poses = infantry ? UINT32_MAX : ~slot_rules::dugInPose;
        Fallen & item = battle.fallen.at(count);
        item.cell = {.x = record.column, .y = record.row};
        item.x = record.x;
        item.y = record.y;
        item.key = record.unitType;
        item.frame = binary::masked(record.frame, poses);
        battle.lossOrder.at(count) = count;
        markWreck(session.map, *type, item.cell, item.frame);
        count++;
    }

    battle.recordedCount = battle.fallenCount = count;
}

} // namespace save_io
