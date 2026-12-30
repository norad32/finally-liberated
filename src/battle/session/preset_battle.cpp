#include "campaign/view.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/platform/files.hpp"
#include "fl/text.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace
{

constexpr int initialDifficulty = 50;
constexpr int openingResourcePoints = 1200;
constexpr int tutorialRegion = 39;
constexpr int lastCoordinate = 127;

} // namespace

bool presetCards(Session * session, const Catalogue * catalogue)
{
    static constexpr std::array<int, 4> preset = {{0x2b8e, 0x2b8c, 0x2b82, 0x2b80}};
    int detachment = 0;

    for (int i = 0; i < 4; i++)
    {
        if ((i == 1) && ((session->flags & session_flag::opening) == 0))
        {
            continue;
        }

        const DetachmentCard * card = findDetachmentCard(catalogue, preset.at(i));

        if ((card == nullptr) || (card->count == 0) || (card->cost <= 0))
        {
            return false;
        }

        session->armies.front().cards.at(detachment) = card;
        session->armies.front().detachmentSlots.at(detachment++) = i + 1;
    }

    return true;
}

namespace
{

bool presetRoster(Game * game)
{
    Session * session = &game->session;

    if (!presetCards(session, &game->catalogue))
    {
        return false;
    }

    Asset file;

    if (!readAsset(game->root, "dat/cmpldr.dat", &file))
    {
        return false;
    }

    Reader companyCommanders = {.p = file.bytes, .left = file.size, .failed = false};
    const unsigned rows = dword(&companyCommanders);
    constexpr size_t presetRow = 27;
    const bool valid = (rows > presetRow) && (rows * record_size::companyCommanderBytes == companyCommanders.left);

    if (valid)
    {
        memcpy(session->companyCommander.data(),
               std::span{companyCommanders.p, companyCommanders.left}
                   .subspan(presetRow * record_size::companyCommanderBytes)
                   .data(),
               sizeof session->companyCommander);
    }

    file = {};

    if (!valid)
    {
        return false;
    }

    if (!readAsset(game->root, "dat/dtchldr.dat", &file))
    {
        return false;
    }

    Reader reader = {.p = file.bytes, .left = file.size, .failed = false};
    const size_t count = dword(&reader);

    if ((count == 0U) || (count * record_size::detachmentCommanderBytes != reader.left))
    {
        return false;
    }

    storage::Buffer<uint8_t> used(count);
    const bool ok = static_cast<bool>(used);

    for (int i = 0; ok && (i < 4) && (session->armies.front().cards.at(i) != nullptr); i++)
    {
        const DetachmentCard * card = session->armies.front().cards.at(i);
        const auto name = chooseName(&game->random, reader, used, card->nationality);
        text::write(session->armies.front().roster.detachmentCommanders.at(i), "%s", name.data());
    }

    file = {};
    return ok;
}

bool beginPreset(Game * game, bool opening)
{
    Session * session = &game->session;

    if (!opening)
    {
        session->difficulty = initialDifficulty;
    }

    session->viewer = 0;
    session->armies = imperialVersusOrk();
    session->armyCount = 2;
    session->resourcePoints = opening ? 0 : openingResourcePoints;
    session->armyType = army_type::imperial;
    session->flags = (opening ? session_flag::opening : session_flag::tutorial) | session_flag::deployment;
    session->enemyRegion = opening ? 0 : tutorialRegion;
    session->zoom = board::fullZoom;

    if (!loadSessionRegions(game))
    {
        return false;
    }

    if (opening)
    {
        session->transferList = TransferList{.initialised = true};
        session->transferDetachments = DetachmentList{.initialised = true};
    }

    const Region * region = battleRegion(*session);
    session->scenario = region->scenario;

    for (unsigned i = 0; i < region->objectiveCount; i++)
    {
        if ((region->objectives.at(i).front() > lastCoordinate) || (region->objectives.at(i).at(1) > lastCoordinate))
        {
            return false;
        }
    }

    if (!loadMap(game->root, region->map.data(), session->map) || !presetRoster(game) || !deployArmies(game, &region->enemy))
    {
        return false;
    }

    if (!loadSessionResources(game))
    {
        return false;
    }

    for (int i = 0; i < session->count; i++)
    {
        session->units.at(i).id = UnitId{game->nextUnitId++};
    }

    game->screen = Screen::Briefing;
    return true;
}

} // namespace

bool beginTutorial(Game * game)
{
    return beginPreset(game, false);
}

bool beginCampaign(Game * game)
{
    game->session.campaignTurn = 0;
    campaign_view::playScene(game, "video/Scene1.smk");
    return beginPreset(game, true);
}
