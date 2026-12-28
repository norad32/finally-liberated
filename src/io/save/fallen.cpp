#include "io/save/fallen.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/writer.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace save_io
{

void writeFallen(Writer * writer, const Battle & battle)
{
    put32(writer, battle.recordedCount);

    for (int i = 0; i < battle.recordedCount; i++)
    {
        const Fallen & item = battle.fallen.at(battle.lossOrder.at(i));
        battle_file::LossRecord record;
        record.column = item.cell.x;
        record.row = static_cast<int16_t>(item.cell.y);
        record.x = item.x;
        record.y = static_cast<int16_t>(item.y);
        record.unitType = item.key;
        record.frame = item.frame;
        write(*writer, record);
    }
}

namespace
{

struct Casualty
{
    const UnitType * unitType;
    int missing;
    int absent;
};

using LossLedger = std::array<Casualty, 2 * map_limits::detachmentSlots * 4>;

void countRosterLosses(const Session * session, LossLedger & ledger, int & unitTypeCount, int side)
{
    for (int j = 0; j < board::detachmentSlots; j++)
    {
        const DetachmentCard * card = session->armies.at(side).cards.at(j);

        if (card == nullptr)
        {
            continue;
        }

        for (int i = 0; i < card->count; i++)
        {
            /* Empty positions at deployment cannot produce wrecks. */
            if ((side == session->viewer) && (session->forceCount != 0) &&
                ((session->armies.at(side).roster.live.at(j) & regiment_record::unitBit(i)) == 0U))
            {
                continue;
            }

            const UnitType * unitType = card->unitTypes.at(i);
            int k = 0;

            while ((k < unitTypeCount) && (ledger.at(k).unitType != unitType))
            {
                k++;
            }

            if (k == unitTypeCount)
            {
                ledger.at(unitTypeCount++).unitType = unitType;
            }

            ledger.at(k).absent++;
            ledger.at(k).missing += squadSize(*unitType);
        }
    }
}

void subtractSurvivors(const Session * session, LossLedger & ledger, int unitTypeCount)
{
    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);

        for (int k = 0; k < unitTypeCount; k++)
        {
            if (ledger.at(k).unitType != unit->unitType)
            {
                continue;
            }

            ledger.at(k).absent--;
            ledger.at(k).missing--;

            if ((unit->flags & unit_flag::squad) != 0U)
            {
                for (int j = 0; j < 4; j++)
                {
                    ledger.at(k).missing -= static_cast<int>(unit->isAlive(j));
                }
            }
        }
    }
}

const UnitType * accountLoss(const Session * session, const Fallen & item, LossLedger & ledger, int unitTypeCount)
{
    constexpr unsigned wreckVariation = 0x1007U;

    if ((mapCell(session->map, item.cell.x, item.cell.y) == nullptr) ||
        (binary::masked(item.frame, ~wreckVariation) != board::wreck) || (item.x >= session->map.width * board::tilePixels) ||
        (item.y < -map_limits::rowBias * board::tilePixels) || (item.y >= session->map.height * board::tilePixels))
    {
        return nullptr;
    }

    int k = 0;

    while ((k < unitTypeCount) && (ledger.at(k).unitType->key != item.key))
    {
        k++;
    }

    if ((k == unitTypeCount) || (--ledger.at(k).missing < 0))
    {
        return nullptr;
    }

    const UnitType * unitType = ledger.at(k).unitType;

    if (((unitType->flags & unit_type_flag::classMask) != unit_type_flag::infantry) &&
        (binary::masked(item.frame, slot_rules::dugInPose) != 0))
    {
        return nullptr;
    }

    return unitType;
}

} // namespace

/* The battle list follows the effects, in insertion order. Reconcile by unit key, since
   the two Ork infantry detachments use the same sheet. Each missing unit accounts for at
   most its original squad size. */
bool readFallen(Session * session, Reader * reader)
{
    constexpr size_t fallenBytes = 14;
    const unsigned count = dword(reader);

    if (reader->failed || (count > session->battle->fallen.size()) || (reader->left != fallenBytes * count))
    {
        return false;
    }

    LossLedger ledger = {};
    int unitTypeCount = 0;

    for (int side = 0; side < session->armyCount; side++)
    {
        countRosterLosses(session, ledger, unitTypeCount, side);
    }

    subtractSurvivors(session, ledger, unitTypeCount);

    for (unsigned i = 0; i < count; i++)
    {
        Fallen & item = session->battle->fallen.at(i);
        session->battle->lossOrder.at(i) = i;
        const auto record = decode<battle_file::LossRecord>(*reader);

        if (!record)
        {
            return false;
        }

        item.cell = {.x = record->column, .y = record->row};
        item.x = record->x;
        item.y = record->y;
        item.key = record->unitType;
        item.frame = record->frame;
        const UnitType * unitType = accountLoss(session, item, ledger, unitTypeCount);

        if (unitType == nullptr)
        {
            return false;
        }

        markWreck(session->map, *unitType, item.cell, item.frame);
    }

    /* A unit that reaches the map edge leaves no wreck. Its surviving members are removed
       without entries in the fallen list. Every missing member of a squad still on the map
       must be recorded. */
    for (int k = 0; k < unitTypeCount; k++)
    {
        const int size = squadSize(*ledger.at(k).unitType);

        if (ledger.at(k).missing > ledger.at(k).absent * size)
        {
            return false;
        }
    }

    session->battle->recordedCount = session->battle->fallenCount = static_cast<int>(count);
    return !reader->failed;
}

} // namespace save_io
