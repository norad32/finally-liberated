#include "battle/muster.hpp"
#include "campaign/view.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/text.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace preset_rules
{

constexpr int initialDifficulty = 50;
constexpr int openingBudget = 1200;
constexpr int trainingRegion = 39;
constexpr int lastCoordinate = 127;

} // namespace preset_rules

bool trainingCards(Session * session, const Catalog * catalog)
{
    /* Only the opening campaign gets the second detachment card. */
    static constexpr std::array<int, 4> preset = {{0x2b8e, 0x2b8c, 0x2b82, 0x2b80}};
    int detachment = 0;

    for (int i = 0; i < 4; i++)
    {
        if ((i == 1) && ((session->flags & match_flag::opening) == 0))
        {
            continue;
        }

        const DetachmentCard * card = findDetachmentCard(catalog, preset.at(i));

        if ((card == nullptr) || (card->count == 0) || (card->price <= 0))
        {
            return false;
        }

        session->armies.front().cards.at(detachment) = card;
        session->armies.front().slots.at(detachment++) = i + 1;
    }

    return true;
}

namespace
{

bool presetRoster(Game * game)
{
    Session * session = &game->session;

    if (!trainingCards(session, &game->catalog))
    {
        return false;
    }

    Asset file;

    if (!readAsset(game->root, "dat/cmpldr.dat", &file))
    {
        return false;
    }

    Reader leaders = {.p = file.bytes, .left = file.size, .failed = false};
    const unsigned rows = dword(&leaders);
    constexpr size_t presetRow = 27;
    const bool valid = (rows > presetRow) && (rows * record_size::companyLeaderBytes == leaders.left);

    if (valid)
    {
        memcpy(session->company_leader.data(),
               std::span{leaders.p, leaders.left}.subspan(presetRow * record_size::companyLeaderBytes).data(),
               sizeof session->company_leader);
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

    if ((count == 0U) || (count * record_size::detachmentLeaderBytes != reader.left))
    {
        return false;
    }

    storage::Buffer<uint8_t> used(count);
    const bool ok = static_cast<bool>(used);

    for (int i = 0; ok && (i < 4) && (session->armies.front().cards.at(i) != nullptr); i++)
    {
        const DetachmentCard * card = session->armies.front().cards.at(i);
        const auto name = chooseName(&game->rng, reader, used, card->type_mask);
        text::write(session->armies.front().roster.names.at(i), "%s", name.data());
    }

    file = {};
    return ok;
}

bool beginPreset(Game * game, bool opening)
{
    Session * session = &game->session;

    if (!opening)
    {
        session->difficulty = preset_rules::initialDifficulty;
    }

    session->owner = 0;
    session->armies = imperialVersusOrk();
    session->army_count = 2;
    session->budget = opening ? 0 : preset_rules::openingBudget;
    session->side = faction_id::imperial;
    session->flags = (opening ? match_flag::opening : match_flag::tutorial) | match_flag::deployment;
    session->enemy_region = opening ? 0 : preset_rules::trainingRegion;
    session->zoom = board::fullZoom;

    if (!loadSessionRegions(game))
    {
        return false;
    }

    if (opening)
    {
        session->reserves = ReserveList{.initialized = true};
        session->reserve_detachments = DetachmentList{.initialized = true};
    }

    const Region * region = battleRegion(session);
    session->scenario = region->scenario;

    for (unsigned i = 0; i < region->objective_count; i++)
    {
        if ((region->objectives.at(i).front() > preset_rules::lastCoordinate) ||
            (region->objectives.at(i).at(1) > preset_rules::lastCoordinate))
        {
            return false;
        }
    }

    if (!loadMap(game->root, region->map.data(), &session->map) || !presetRoster(game) || !trainingForces(game, &region->enemy))
    {
        return false;
    }

    if (!trainingResources(game))
    {
        return false;
    }

    for (int i = 0; i < session->count; i++)
    {
        session->units.at(i).id = UnitId{game->nextUnitId++};
    }

    game->screen = Screen::Training;
    return true;
}

} // namespace

bool beginTraining(Game * game)
{
    return beginPreset(game, false);
}

bool beginCampaign(Game * game)
{
    campaign_view::playScene(game, "video/Scene1.smk");
    return beginPreset(game, true);
}
