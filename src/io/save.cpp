#include "fl/io/save.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/record_size.hpp"
#include "fl/platform/files.hpp"
#include "fl/runtime.hpp"
#include "fl/session.hpp"
#include "fl/text.hpp"
#include "io/save/battle.hpp"
#include "io/save/format.hpp"
#include "io/save/header.hpp"
#include "io/save/session.hpp"
#include "io/save/staging.hpp"
#include "io/save/writer.hpp"
#include "io/structures.hpp"
#include <array>
#include <cstddef>
#include <cstring>
#include <utility>

namespace
{

bool canSaveSession(const Session & session, int slot)
{
    if (session.strategicMap)
    {
        return (slot != 0) && !session.battle && (session.force_count != 0) &&
               (session.difficulty == slot_rules::campaignDifficulty);
    }

    return save_io::canSaveBattle(session, slot);
}

bool writeSlot(SaveFile & file, Game & game, int slot, const char * title)
{
    const Session & session = game.session;
    // Region slices cannot exceed their source. Allow for the tutorial roster and all tactical records.
    constexpr size_t fixedBudget = 32768;
    constexpr size_t unitBudget = 152;
    save_io::Writer writer{session.region_file.size + fixedBudget + (structure_io::recordBytes * session.map.structures) +
                           (unitBudget * session.count)};
    save_io::writeSlotHeader(writer, session, title, slot, game.shared_turn);
    save_io::writeSessionBody(writer, session);

    if (session.battle)
    {
        save_io::writeBattle(writer, session);
    }

    return !writer.failed && save_io::validateSlot(game, writer.contents(), slot) && file.commit(slot, writer.contents());
}

} // namespace

bool loadSlot(Game * game, int slot)
{
    constexpr size_t pathBytes = 24;
    std::array<char, pathBytes> path{};
    text::write(path, "%d.dat", slot);
    Asset file;
    return (game->saves != nullptr) && readAsset(game->saves, path.data(), &file) &&
           save_io::restoreSlot(*game, std::move(file));
}

bool saveSlot(Game * game, int slot, const char * title)
{
    if (((*title) == 0) || (strlen(title) >= record_size::titleBytes) || (game->saves == nullptr) || (slot < 0) ||
        !canSaveSession(game->session, slot))
    {
        return false;
    }

    constexpr int temporaryAttempts = 32768;
    SaveFile file;

    for (int attempt = 0; attempt < temporaryAttempts; attempt++)
    {
        const int number = drawAt(&game->rng, "temporary_save:1");

        const auto result = file.tryCreate(game->saves, number);

        if (result == SaveFile::CreateResult::Created)
        {
            return writeSlot(file, *game, slot, title);
        }

        if (result != SaveFile::CreateResult::NameInUse)
        {
            break;
        }
    }

    return false;
}
