#include "fl/io/save.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/record_size.hpp"
#include "fl/platform/files.hpp"
#include "fl/runtime.hpp"
#include "fl/session.hpp"
#include "fl/text.hpp"
#include "io/save/battle.hpp"
#include "io/save/header.hpp"
#include "io/save/session.hpp"
#include "io/save/staging.hpp"
#include "io/save/writer.hpp"
#include "io/structures.hpp"
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <expected>
#include <format>
#include <string>
#include <system_error>
#include <utility>

namespace
{

std::unexpected<SaveError> refuse(SaveFailure kind, std::string detail)
{
    return std::unexpected(SaveError{.kind = kind, .detail = std::move(detail)});
}

// Call right after the file operation that failed.
std::unexpected<SaveError> refuseFile()
{
    const int reason = errno;
    const bool full = (reason == ENOSPC);
    return refuse(full ? SaveFailure::DiskFull : SaveFailure::NotWritable, std::generic_category().message(reason));
}

std::expected<void, SaveError> canSaveSession(const Session & session, int slot)
{
    if (!session.strategicMap)
    {
        return save_io::canSaveBattle(session, slot);
    }

    if ((slot == 0) || session.battle || (session.forceCount == 0))
    {
        return refuse(SaveFailure::Unsupported, "this campaign can't be saved");
    }

    return {};
}

std::expected<void, SaveError> storeSlot(SaveFile & file, Game & game, int slot, const char * title)
{
    const auto contents = writeSave(game, slot, title);

    if (!contents)
    {
        return std::unexpected(contents.error());
    }

    if (auto loaded = save_io::canLoad(game, contents->asFile()); !loaded)
    {
        return refuse(SaveFailure::NotLoadable, std::move(loaded.error().detail));
    }

    if (!file.commit(slot, contents->asFile()))
    {
        return refuseFile();
    }

    return {};
}

} // namespace

std::expected<Asset, SaveError> writeSave(const Game & game, int slot, const char * title)
{
    const Session & session = game.session;
    // An estimate. The writer asks for more if this isn't enough.
    constexpr size_t fixedBudget = 32768;
    constexpr size_t unitBudget = 152;
    save_io::Writer writer{session.regionFile.size + fixedBudget + (structure_io::recordBytes * session.map.structures) +
                           (unitBudget * session.count)};
    save_io::writeSlotHeader(writer, session, title, slot, game.sharedTurn);
    save_io::writeSessionBody(writer, session);

    if (session.battle)
    {
        save_io::writeBattle(writer, session);
    }

    if (writer.failed)
    {
        return refuse(SaveFailure::NotLoadable, "a part of the game can't be written");
    }

    writer.storage.size = writer.used;
    return std::move(writer.storage);
}

std::expected<void, LoadError> loadSlot(Game * game, int slot)
{
    constexpr size_t pathBytes = 24;
    std::array<char, pathBytes> path{};
    text::write(path, "%d.dat", slot);
    Asset file;

    if ((game->saves == nullptr) || !readAsset(game->saves, path.data(), &file))
    {
        return std::unexpected(LoadError{.kind = LoadFailure::Missing, .detail = std::format("cannot read {}", path.data())});
    }

    return save_io::restoreSlot(*game, std::move(file));
}

std::expected<void, SaveError> saveSlot(Game * game, int slot, const char * title)
{
    if (((*title) == 0) || (strlen(title) >= record_size::titleBytes) || (game->saves == nullptr) || (slot < 0))
    {
        return refuse(SaveFailure::NotWritable, "no title or folder");
    }

    if (auto allowed = canSaveSession(game->session, slot); !allowed)
    {
        return allowed;
    }

    constexpr int temporaryAttempts = 32768;
    SaveFile file;

    for (int attempt = 0; attempt < temporaryAttempts; attempt++)
    {
        const int number = drawAt(&game->rng, "temporary_save:1");

        const auto result = file.tryCreate(game->saves, number);

        if (result == SaveFile::CreateResult::Created)
        {
            return storeSlot(file, *game, slot, title);
        }

        if (result != SaveFile::CreateResult::NameInUse)
        {
            return refuseFile();
        }
    }

    return refuse(SaveFailure::NotWritable, "no free name for a temporary file");
}
