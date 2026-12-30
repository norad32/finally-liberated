#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include "fl/runtime.hpp"
#include "fl/text.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <span>
#include <utility>

bool loadSessionRegions(Game * game)
{
    Session * session = &game->session;
    game->sessions_begun++;
    session->regionCount = 0;
    session->regions.fill({});
    Asset file;
    memset(session->regiment.data(), 0, sizeof session->regiment);

    if (!readAsset(game->root, "dat/cmpopn.dat", &file))
    {
        return false;
    }

    Reader records = readerOf(file.asFile().contents());

    if (!readRegions(&records, session->regions, &game->random, &game->catalogue) || (records.left != 0U))
    {
        return false;
    }

    session->regionCount = map_limits::regionCount;
    return true;
}

namespace
{

bool prepareRegionalBattle(Game * game, int region, Session * old, const Region * target, Game * next, Session * session)
{
    if (old->campaign_path.front() != 0)
    {
        memcpy(session->campaign_path.data(), old->campaign_path.data(), sizeof session->campaign_path);
    }
    else if (old->savedProgress.size() >= session->campaign_path.size())
    {
        const auto path = std::span{old->savedProgress}.last(session->campaign_path.size());
        std::ranges::copy(path, session->campaign_path.begin());
    }

    text::write(session->campaign_path, "mpp\\%s", target->map.data());
    session->armies.front().source = old->armies.front().source;
    session->transferList = old->transferList;
    session->transferDetachments = old->transferDetachments;
    session->campaignRegimentCount = old->campaignRegimentCount;
    session->campaignRegimentIndex = old->campaignRegimentIndex;
    session->campaignRegiments = old->campaignRegiments;
    const bool defending = (session->flags & session_flag::defence) != 0;

    if (!defending)
    {
        session->campaignRegiments.at(session->campaignRegimentIndex).actions--;
    }

    session->regionCount = old->regionCount;
    session->regions = old->regions;
    memcpy(session->regiment.data(), old->regiment.data(), sizeof session->regiment);
    session->armies.front().roster = old->armies.front().roster;
    session->armies.front().companies = old->armies.front().companies;
    memcpy(session->view.casualtyScreen.labels.data(),
           old->view.casualtyScreen.labels.data(),
           sizeof session->view.casualtyScreen.labels);
    session->armies.front().cards = old->armies.front().cards;
    session->armies.front().company = old->armies.front().company;
    session->armies.front().detachmentSlots = old->armies.front().detachmentSlots;
    bool ok = loadMap(game->root, target->map.data(), session->map);

    for (unsigned i = 0; ok && (i < target->objectiveCount); i++)
    {
        ok = mapTile(session->map,
                     static_cast<int32_t>(target->objectives.at(i).front()),
                     static_cast<int32_t>(target->objectives.at(i).at(1))) != nullptr;
    }

    /* A mobile regiment fights before the permanent garrison. Decode it in
       the staged field so rollback never changes the strategic map's garrison. */
    Region * field = &session->regions.at(region);

    if (ok && !defending && (!field->mobile.empty()))
    {
        Reader raw = readerOf(field->mobile);
        ok = readRegiment(&raw, &field->enemy, &game->catalogue) && (raw.left == 0U);

        if (ok)
        {
            memcpy(field->enemy.strips.data(), target->enemy.strips.data(), sizeof field->enemy.strips);
        }
    }

    ok = ok && deployArmies(next, &field->enemy) && loadSessionResources(next);

    if (ok)
    {
        session->strategicMap = std::move(old->strategicMap);

        if (!defending)
        {
            session->strategicMap->actions--;
        }

        endSession(game);

        for (int i = 0; i < session->count; i++)
        {
            session->units.at(i).id = UnitId{game->nextUnitId++};
        }

        game->session = std::move(*session);
        game->random = next->random;
        game->screen = Screen::Briefing;
    }
    else
    {
        endSession(next);
    }

    return ok;
}

} // namespace

/* Stage the new field independently. The strategic streams still borrow
   the original region file, which changes owners only on success. */
bool attackRegion(Game * game, int region)
{
    Session * old = &game->session;

    if (!old->strategicMap || (old->strategicMap->actions == 0) || (static_cast<unsigned>(region) >= map_limits::regionCount))
    {
        return false;
    }

    const Region * target = &old->regions.at(region);

    if (((target->enemy.detachmentCount == 0) && target->mobile.empty()) || (strpbrk(target->map.data(), "/\\:") != nullptr) ||
        (strstr(target->map.data(), "..") != nullptr))
    {
        return false;
    }

    const std::unique_ptr<Game> staged{new (std::nothrow) Game{}};
    Game * next = staged.get();

    if (next == nullptr)
    {
        return false;
    }

    next->root = game->root;
    static_cast<Catalogue &>(next->catalogue) = game->catalogue.asCatalogue();
    next->random = game->random;
    next->extra_clock_env = game->extra_clock_env;
    Session * session = &next->session;
    session->difficulty = old->difficulty;
    session->resourcePoints = old->resourcePoints;
    session->armyType = old->armyType;
    session->flags = old->flags | session_flag::deployment;
    /* Keep the previous turn counters through the briefing, until tactical play starts. */
    session->turn = old->turn;
    session->last_pending = old->last_pending;
    session->campaignTurn = old->campaignTurn;
    memcpy(session->targets.data(), old->targets.data(), sizeof session->targets);
    session->substep = old->substep;
    session->victory = old->victory;
    session->noCompanyCommander = old->noCompanyCommander;
    session->scenes_seen = old->scenes_seen;
    session->scenes_requested = old->scenes_requested;
    memcpy(session->unlocks.data(), old->unlocks.data(), sizeof session->unlocks);
    session->scenario = target->scenario;
    session->enemyRegion = region;
    session->zoom = board::fullZoom;
    session->savedProgress = old->savedProgress;

    /* The fixed-size path survives a change of battlefield. The new
       filename overwrites only the bytes through its terminator. */
    return prepareRegionalBattle(game, region, old, target, next, session);
}
