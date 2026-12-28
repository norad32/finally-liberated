#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/platform/files.hpp"
#include "fl/runtime.hpp"
#include "fl/text.hpp"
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
    session->regionFile = {};
    session->regionCount = 0;
    memset(session->regions.data(), 0, sizeof session->regions);
    memset(session->regiment.data(), 0, sizeof session->regiment);

    if (!readAsset(game->root, "dat/cmpopn.dat", &session->regionFile))
    {
        return false;
    }

    Reader records = {.p = session->regionFile.bytes, .left = session->regionFile.size, .failed = false};

    if (!readRegions(&records, session->regions, &game->rng, &game->catalog) || (records.left != 0U))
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
    else if ((old->saved_session.p != nullptr) && (old->saved_session.left >= sizeof session->campaign_path))
    {
        memcpy(session->campaign_path.data(),
               old->saved_session.remaining().last(session->campaign_path.size()).data(),
               sizeof session->campaign_path);
    }

    text::write(session->campaign_path, "mpp\\%s", target->map.data());
    session->armies.front().source = old->armies.front().source;
    session->reserves = old->reserves;
    session->reserve_detachments = old->reserve_detachments;
    session->forceCount = old->forceCount;
    session->force_index = old->force_index;
    session->forces = old->forces;
    const bool defending = (session->flags & session_flag::defense) != 0;

    if (!defending)
    {
        session->forces.at(session->force_index).actions--;
    }

    session->regionCount = old->regionCount;
    memcpy(session->regions.data(), old->regions.data(), sizeof session->regions);
    memcpy(session->regiment.data(), old->regiment.data(), sizeof session->regiment);
    session->armies.front().roster = old->armies.front().roster;
    session->armies.front().companies = old->armies.front().companies;
    memcpy(session->view.report.labels.data(), old->view.report.labels.data(), sizeof session->view.report.labels);
    session->armies.front().cards = old->armies.front().cards;
    session->armies.front().company = old->armies.front().company;
    session->armies.front().slots = old->armies.front().slots;
    bool ok = loadMap(game->root, target->map.data(), session->map);

    for (unsigned i = 0; ok && (i < target->objectiveCount); i++)
    {
        ok = mapCell(session->map,
                     static_cast<int32_t>(target->objectives.at(i).front()),
                     static_cast<int32_t>(target->objectives.at(i).at(1))) != nullptr;
    }

    /* A mobile guard fights before the permanent garrison. Decode it in
       the staged field so rollback never changes the strategic map's resident. */
    Region * field = &session->regions.at(region);

    if (ok && !defending && (field->mobile.p != nullptr))
    {
        Reader raw = field->mobile;
        ok = readRegiment(&raw, &field->enemy, &game->catalog) && (raw.left == 0U);

        if (ok)
        {
            memcpy(field->enemy.strips.data(), target->enemy.strips.data(), sizeof field->enemy.strips);
        }
    }

    ok = ok && deployArmies(next, &field->enemy) && loadSessionResources(next);

    if (ok)
    {
        session->regionFile = std::move(old->regionFile);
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
        game->rng = next->rng;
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

    if ((target->enemy.detachmentCount == 0) || (strpbrk(target->map.data(), "/\\:") != nullptr) ||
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
    static_cast<Catalog &>(next->catalog) = game->catalog.asCatalog();
    next->rng = game->rng;
    next->extra_clock_env = game->extra_clock_env;
    Session * session = &next->session;
    session->difficulty = old->difficulty;
    session->budget = old->budget;
    session->side = old->side;
    session->flags = old->flags | session_flag::deployment;
    /* Keep the previous turn counters through the briefing, until tactical play starts. */
    session->round = old->round;
    session->last_pending = old->last_pending;
    session->stage = old->stage;
    memcpy(session->targets.data(), old->targets.data(), sizeof session->targets);
    session->substep = old->substep;
    session->victory = old->victory;
    session->no_leader = old->no_leader;
    session->scenes_seen = old->scenes_seen;
    session->scenes_requested = old->scenes_requested;
    memcpy(session->unlocks.data(), old->unlocks.data(), sizeof session->unlocks);
    session->scenario = target->scenario;
    session->enemyRegion = region;
    session->zoom = board::fullZoom;
    session->saved_session = old->saved_session;

    /* The fixed-size path survives a change of battlefield. The new
       filename overwrites only the bytes through its terminator. */
    return prepareRegionalBattle(game, region, old, target, next, session);
}
