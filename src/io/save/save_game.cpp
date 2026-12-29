#include "fl/io/save/save_game.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/header_file.hpp"
#include "io/save/header.hpp"
#include "io/save/load_log.hpp"
#include <bit>
#include <cstdint>
#include <expected>
#include <format>
#include <set>
#include <span>
#include <utility>
#include <vector>

namespace save_io
{

namespace
{

bool checkUnits(LoadLog & log, const SavedPlayer & player, std::set<uint32_t> & ids)
{
    int detachment = 0;

    for (const auto & company : player.companies)
    {
        for (const auto & saved : company.detachments)
        {
            const Place place{log, "detachment", ++detachment};
            int number = 0;

            for (const auto & unit : saved.units)
            {
                const Place unitPlace{log, "unit", ++number};

                if (!ids.insert(unit.unit.id).second)
                {
                    return log.reject(LoadFailure::Damaged, "unit number {} is used twice", unit.unit.id);
                }
            }
        }
    }

    return true;
}

bool checkBattle(LoadLog & log, const SavedBattle & battle)
{
    std::set<uint32_t> ids;
    int army = 0;

    for (const auto & player : battle.players)
    {
        const Place place{log, "army", ++army};

        if (!checkUnits(log, player, ids))
        {
            return false;
        }
    }

    for (const uint32_t reference : {battle.selection.selected, battle.selection.priorSelection})
    {
        if ((reference != 0U) && !ids.contains(reference - 1))
        {
            return log.reject(LoadFailure::Damaged, "the selected unit doesn't exist");
        }
    }

    return true;
}

} // namespace

std::expected<SaveGame, LoadError> decodeSave(std::span<const uint8_t> bytes)
{
    Reader start = readerOf(bytes);

    if (const auto saveSlotRecord = decode<header_file::SlotRecord>(start);
        saveSlotRecord && (saveSlotRecord->version != saveVersion))
    {
        return std::unexpected(LoadError{
            .kind = LoadFailure::UnknownVersion,
            .detail = std::format("version {} instead of {}", saveSlotRecord->version, saveVersion),
        });
    }

    Reader reader = readerOf(bytes);
    RecordReader file{reader};
    SaveGame saved;
    file(saved);

    if (const auto & missing = file.missing())
    {
        // No save has more records than bytes, so the number itself is wrong.
        const bool damaged = missing->count > bytes.size();

        return std::unexpected(LoadError{
            .kind = damaged ? LoadFailure::Damaged : LoadFailure::TooShort,
            .detail = std::format("{} records should follow at byte {}, but the file ends after {} bytes",
                                  missing->count,
                                  bytes.size() - missing->left,
                                  bytes.size()),
        });
    }

    if (reader.failed)
    {
        return std::unexpected(LoadError{
            .kind = LoadFailure::TooShort,
            .detail = std::format("the file ends after {} bytes", bytes.size()),
        });
    }

    return saved;
}

std::vector<uint8_t> encodeSave(const SaveGame & game)
{
    return encode(game);
}

std::expected<void, LoadError> checkSave(const SaveGame & game)
{
    LoadLog log;

    if ((game.playMode > 1U) || !isValidHint(std::bit_cast<int>(game.saveSlotRecord.flags), game.saveSlotRecord.battle))
    {
        log.reject(LoadFailure::Damaged, "the header doesn't fit");
        return std::unexpected(log.error());
    }

    if (game.battle && !checkBattle(log, *game.battle))
    {
        return std::unexpected(log.error());
    }

    return {};
}

} // namespace save_io
