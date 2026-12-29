#include "battle_view/view.hpp"
#include "fl/battle/ai_army.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/deployment_areas.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <span>
#include <utility>

namespace
{

constexpr int minimumResourcePoints = 250;
constexpr int mapCount = 35;

} // namespace

/* A rejected purchase leaves the deployment strip available to the next company slot.
   Equality with the spending cap is refused. */
int deploymentCards(const Game * game,
                    const Regiment * enemy,
                    int resourcePoints,
                    std::array<int, map_limits::detachmentSlots> & indices)
{
    const Session * session = &game->session;
    int totalCost = 0;
    int strip = 0;
    int floor = minimumResourcePoints;

    if ((session->flags & session_flag::quickBattle) == 0)
    {
        constexpr int normal = 100;
        constexpr int increment = 250;
        const int tier = 1 + static_cast<int>(session->difficulty >= normal) + static_cast<int>(session->difficulty > normal);
        floor = tier * increment;

        if (session->enemyRegion == board::fortress)
        {
            floor *= 2;
        }
    }

    const int availableResourcePoints = resourcePoints < floor ? floor : resourcePoints;

    for (int i = 0; i < enemy->detachmentCount; i++)
    {
        if (enemy->keys.at(i) < 0)
        {
            continue;
        }

        const DetachmentCard * card = findDetachmentCard(&game->catalogue, enemy->keys.at(i));

        if (card == nullptr)
        {
            return 0;
        }

        const auto & tiles = enemy->strips.at(strip);

        if ((tiles.front().x < 0) || (tiles.front().y < 0) ||
            (totalCost + card->cost >= session->difficulty * availableResourcePoints / board::percent))
        {
            continue;
        }

        if (std::cmp_not_equal(enemy->strength.at(i), card->count))
        {
            return 0;
        }

        totalCost += card->cost;
        indices.at(strip++) = i;
    }

    return strip;
}

namespace
{

bool regionalArmy(Game * game, int armyIndex, const Regiment * enemy, int resourcePoints)
{
    Session * session = &game->session;
    std::array<int, map_limits::detachmentSlots> indices{};
    int totalCost = 0;
    const int count = deploymentCards(game, enemy, resourcePoints, indices);

    for (int strip = 0; strip < count; strip++)
    {
        const int i = indices.at(strip);
        const DetachmentCard * card = findDetachmentCard(&game->catalogue, enemy->keys.at(i));
        const auto & tiles = enemy->strips.at(strip);

        if (session->campaignRegimentCount != 0)
        {
            for (int j = 0; j < card->count; j++)
            {
                if ((tiles.at(j).x == 0) && (tiles.at(j).y == -2) && (tiles.at(j).facing == 0))
                {
                    continue;
                }

                if ((static_cast<unsigned>(tiles.at(j).x) >= static_cast<unsigned>(session->map.width)) ||
                    (static_cast<unsigned>(tiles.at(j).y) >= static_cast<unsigned>(session->map.height)) ||
                    (static_cast<unsigned>(tiles.at(j).facing) >= board::directions) ||
                    (mapTile(session->map, tiles.at(j).x, tiles.at(j).y) == nullptr))
                {
                    return false;
                }
            }
        }

        Army & army = session->armies.at(armyIndex);
        army.company.at(i) = enemy->company.at(i);
        army.detachmentSlots.at(i) = enemy->detachmentSlots.at(i);
        addDetachment(*game, armyIndex, *card, i, &tiles);
        totalCost += card->cost;
    }

    session->armies.at(armyIndex).moraleScore = totalCost;

    return totalCost > 0;
}

} // namespace

bool deployArmies(Game * game, const Regiment * enemy)
{
    Session * session = &game->session;

    /* On a counterattack the computer builds first, against the empty player's minimum resource points.
       Both armies auto-place. */
    if ((session->flags & session_flag::defence) != 0)
    {
        session->viewer = 1;
        setOnlyHuman(*session, session->viewer);
        session->armies.front().armyType = army_type::ork;
        session->armies.at(1).armyType = army_type::imperial;
        const CampaignRegiment * campaignRegiment = &session->campaignRegiments.at(session->campaignRegimentIndex);
        session->armies.at(1).roster = campaignRegiment->roster;
        session->armies.front().companies = enemy->companies;
        session->armies.at(1).companies = campaignRegiment->companies;
        session->armies.front().cards.fill(nullptr);

        if (!regionalArmy(game, 0, enemy, 0) || !deployArmy(*session, 0))
        {
            return false;
        }

        for (int i = 0; i < session->count; i++)
        {
            positionSquadMembers(*game, session->units.at(i));
        }

        session->selected = session->count;

        for (int i = 0; (i < board::detachmentSlots) && (campaignRegiment->cards.at(i) != nullptr); i++)
        {
            Army & army = session->armies.at(1);
            army.company.at(i) = campaignRegiment->company.at(i);
            army.detachmentSlots.at(i) = campaignRegiment->detachmentSlots.at(i);
            addDetachment(*game, 1, *campaignRegiment->cards.at(i), i, nullptr);
        }

        if ((session->selected == session->count) || !deployArmy(*session, 1))
        {
            return false;
        }

        for (int i = session->selected; i < session->count; i++)
        {
            positionSquadMembers(*game, session->units.at(i));
        }

        return true;
    }

    for (int i = 0; (i < board::detachmentSlots) && (session->armies.front().cards.at(i) != nullptr); i++)
    {
        addDetachment(*game, 0, *session->armies.front().cards.at(i), i, nullptr);
    }

    if (!deployArmy(*session, 0))
    {
        return false;
    }

    for (int i = 0; i < session->count; i++)
    {
        positionSquadMembers(*game, session->units.at(i));
    }

    if (!regionalArmy(game, 1, enemy, session->armies.front().moraleScore))
    {
        return false;
    }

    /* A mobile army deploys on its own edge but retains anchors from the stationary deployment
       grid. */
    if (binary::masked(battleRegion(*session)->mobileKind, regiment_record::mobile) != 0)
    {
        const DeploymentAreas savedDeploymentAreas = session->deploymentAreas;

        if (!deployArmy(*session, 1))
        {
            return false;
        }

        session->deploymentAreas = savedDeploymentAreas;
    }

    return true;
}

bool musterAi(Game * game, int armyIndex)
{
    Session * session = &game->session;
    const int armyType = session->armies.at(armyIndex).armyType;

    if ((armyType != army_type::ork) && (armyType != army_type::imperial))
    {
        return false;
    }

    const Regiment & region = session->regions.at(session->enemyRegion).enemy;
    const Regiment army = aiArmy(game->catalogue, region, armyType, session->armies.at(armyIndex).resourcePoints, game->random);
    const int first = session->count;
    session->armies.at(armyIndex).companies = army.companies;

    if (!regionalArmy(game, armyIndex, &army, session->armies.at(armyIndex).resourcePoints) ||
        !deployArmy(*session, armyIndex, &game->random, game->playMode != 0))
    {
        return false;
    }

    for (Unit & unit : std::span{session->units}.first(session->count).subspan(first))
    {
        unit.id = UnitId{game->nextUnitId++};
    }

    session->enemyRegion = (drawAt(&game->random, "quick_menu:2") % mapCount) + 1;
    return true;
}

bool startQuickBattle(Game * game)
{
    Session * session = &game->session;
    session->viewer = firstHuman(*session);

    for (int i = 0; i < session->count; i++)
    {
        positionSquadMembers(*game, session->units.at(i));
    }

    return battle_view::start(game);
}

bool prepareArmies(Game & game, int armyIndex)
{
    for (; armyIndex < game.session.armyCount; armyIndex++)
    {
        if (isHuman(game.session, armyIndex))
        {
            return editArmy(game, armyIndex);
        }

        if (!musterAi(&game, armyIndex))
        {
            return false;
        }
    }

    return startQuickBattle(&game);
}
