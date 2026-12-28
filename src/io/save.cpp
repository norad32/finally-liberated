#include "fl/io/save.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/platform/files.hpp"
#include "fl/runtime.hpp"
#include "fl/session.hpp"
#include "fl/text.hpp"
#include "io/save/battle.hpp"
#include "io/save/header.hpp"
#include "io/save/roster.hpp"
#include "io/save/session.hpp"
#include "io/save/staging.hpp"
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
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

std::expected<void, SaveError> canSaveSession(const Session & session, int saveSlotNumber)
{
    if (!session.strategicMap)
    {
        return save_io::canSaveBattle(session, saveSlotNumber);
    }

    if ((saveSlotNumber == 0) || session.battle || (session.campaignRegimentCount == 0))
    {
        return refuse(SaveFailure::Unsupported, "this campaign can't be saved");
    }

    return {};
}

std::expected<void, SaveError> storeSaveSlot(SaveFile & file, const Game & game, int saveSlotNumber, const char * title)
{
    const auto saved = captureSave(game, saveSlotNumber, title);

    if (!saved)
    {
        return std::unexpected(saved.error());
    }

    const auto bytes = save_io::encodeSave(*saved);
    const auto loaded =
        save_io::decodeSave(bytes).and_then([&game](const auto & decoded) { return save_io::canLoad(game, decoded); });

    if (!loaded)
    {
        return refuse(SaveFailure::NotLoadable, loaded.error().detail);
    }

    if (!file.commit(saveSlotNumber, bytes))
    {
        return refuseFile();
    }

    return {};
}

} // namespace

std::expected<save_io::SaveGame, SaveError> captureSave(const Game & game, int saveSlotNumber, const char * title)
{
    const Session & session = game.session;
    save_io::SaveGame saved{
        .saveSlotRecord = save_io::captureSaveSlot(session, title, saveSlotNumber),
        .progress = save_io::captureProgress(session),
        .playMode = static_cast<uint32_t>(game.playMode),
    };
    const bool quickBattle = (session.flags & session_flag::quickBattle) != 0;

    if (!quickBattle)
    {
        saved.campaign = save_io::captureCampaign(session);
    }

    if (session.battle)
    {
        saved.battle = save_io::captureBattle(session);
    }

    if ((quickBattle && !save_io::captureQuickBattleRosters(session, saved.players)) || (!quickBattle && !saved.campaign) ||
        (session.battle && !saved.battle))
    {
        return refuse(SaveFailure::NotLoadable, "a part of the game can't be saved");
    }

    return saved;
}

std::expected<Repairs, LoadError> loadSlot(Game * game, int saveSlotNumber)
{
    constexpr size_t pathBytes = 24;
    std::array<char, pathBytes> path{};
    text::write(path, "%d.dat", saveSlotNumber);
    Asset file;

    if ((game->saves == nullptr) || !readAsset(game->saves, path.data(), &file))
    {
        return std::unexpected(LoadError{.kind = LoadFailure::Missing, .detail = std::format("cannot read {}", path.data())});
    }

    return save_io::restoreSaveSlot(*game, file.asFile().contents());
}

std::expected<void, SaveError> saveSlot(Game * game, int saveSlotNumber, const char * title)
{
    if (((*title) == 0) || (strlen(title) >= record_size::titleBytes) || (game->saves == nullptr) || (saveSlotNumber < 0))
    {
        return refuse(SaveFailure::NotWritable, "no title or folder");
    }

    if (auto allowed = canSaveSession(game->session, saveSlotNumber); !allowed)
    {
        return allowed;
    }

    constexpr int temporaryAttempts = 32768;
    SaveFile file;

    for (int attempt = 0; attempt < temporaryAttempts; attempt++)
    {
        const int number = drawAt(&game->random, "temporary_save:1");

        const auto result = file.tryCreate(game->saves, number);

        if (result == SaveFile::CreateResult::Created)
        {
            return storeSaveSlot(file, *game, saveSlotNumber, title);
        }

        if (result != SaveFile::CreateResult::NameInUse)
        {
            return refuseFile();
        }
    }

    return refuse(SaveFailure::NotWritable, "no free name for a temporary file");
}
