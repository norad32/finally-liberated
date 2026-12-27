#include "battle_view/view.hpp"
#include "fl/battle/ai_army.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/deployment_zones.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <span>
#include <utility>

namespace
{

constexpr int minimumBudget = 250;
constexpr int mapCount = 35;

} // namespace

/* A rejected purchase leaves the deployment strip available to the next company slot.
   Equality with the spending cap is refused. */
int deploymentCards(const Game * game,
                    const Regiment * enemy,
                    int budget,
                    std::array<int, map_limits::detachmentSlots> & indices)
{
    const Session * session = &game->session;
    int spent = 0;
    int strip = 0;
    int floor = minimumBudget;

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

    const int points = budget < floor ? floor : budget;

    for (int i = 0; i < enemy->detachmentCount; i++)
    {
        // An Imperial AI has no match for some Ork detachments.
        if (enemy->keys.at(i) < 0)
        {
            continue;
        }

        const DetachmentCard * card = findDetachmentCard(&game->catalog, enemy->keys.at(i));

        if (card == nullptr)
        {
            return 0;
        }

        const auto & cells = enemy->strips.at(strip);

        if ((cells.front().x < 0) || (cells.front().y < 0) ||
            (spent + card->price >= session->difficulty * points / board::percent))
        {
            continue;
        }

        if (std::cmp_not_equal(enemy->strength.at(i), card->count))
        {
            return 0;
        }

        spent += card->price;
        indices.at(strip++) = i;
    }

    return strip;
}

namespace
{

bool regionalForce(Game * game, int side, const Regiment * enemy, int budget)
{
    Session * session = &game->session;
    std::array<int, map_limits::detachmentSlots> indices{};
    int spent = 0;
    const int count = deploymentCards(game, enemy, budget, indices);

    for (int strip = 0; strip < count; strip++)
    {
        const int i = indices.at(strip);
        const DetachmentCard * card = findDetachmentCard(&game->catalog, enemy->keys.at(i));
        const auto & cells = enemy->strips.at(strip);

        if (session->forceCount != 0)
        {
            for (int j = 0; j < card->count; j++)
            {
                if ((cells.at(j).x == 0) && (cells.at(j).y == -2) && (cells.at(j).facing == 0))
                {
                    continue;
                }

                if ((static_cast<unsigned>(cells.at(j).x) >= static_cast<unsigned>(session->map.width)) ||
                    (static_cast<unsigned>(cells.at(j).y) >= static_cast<unsigned>(session->map.height)) ||
                    (static_cast<unsigned>(cells.at(j).facing) >= board::directions) ||
                    (mapCell(session->map, cells.at(j).x, cells.at(j).y) == nullptr))
                {
                    return false;
                }
            }
        }

        Army & army = session->armies.at(side);
        army.company.at(i) = enemy->company.at(i);
        army.slots.at(i) = enemy->slots.at(i);
        addDetachment(*game, side, *card, i, &cells);
        spent += card->price;
    }

    session->armies.at(side).points = spent;

    return spent > 0;
}

} // namespace

bool deployArmies(Game * game, const Regiment * enemy)
{
    Session * session = &game->session;

    /* On a counterattack the AI builds first, against the empty player's minimum budget.
       Both armies auto-place. */
    if ((session->flags & session_flag::defense) != 0)
    {
        session->viewer = 1;
        setOnlyHuman(*session, session->viewer);
        session->armies.front().faction = faction_id::ork;
        session->armies.at(1).faction = faction_id::imperial;
        const CampaignForce * force = &session->forces.at(session->force_index);
        session->armies.at(1).roster = force->roster;
        session->armies.front().companies = enemy->companies;
        session->armies.at(1).companies = force->companies;
        session->armies.front().cards.fill(nullptr);

        if (!regionalForce(game, 0, enemy, 0) || !deployForce(*session, 0))
        {
            return false;
        }

        for (int i = 0; i < session->count; i++)
        {
            scatterSquadMembers(game->session, session->units.at(i), CosmeticRandom{game->rng});
        }

        session->selected = session->count;

        for (int i = 0; (i < board::detachmentSlots) && (force->cards.at(i) != nullptr); i++)
        {
            Army & army = session->armies.at(1);
            army.company.at(i) = force->company.at(i);
            army.slots.at(i) = force->slots.at(i);
            addDetachment(*game, 1, *force->cards.at(i), i, nullptr);
        }

        if ((session->selected == session->count) || !deployForce(*session, 1))
        {
            return false;
        }

        for (int i = session->selected; i < session->count; i++)
        {
            scatterSquadMembers(game->session, session->units.at(i), CosmeticRandom{game->rng});
        }

        return true;
    }

    for (int i = 0; (i < board::detachmentSlots) && (session->armies.front().cards.at(i) != nullptr); i++)
    {
        addDetachment(*game, 0, *session->armies.front().cards.at(i), i, nullptr);
    }

    if (!deployForce(*session, 0))
    {
        return false;
    }

    for (int i = 0; i < session->count; i++)
    {
        scatterSquadMembers(game->session, session->units.at(i), CosmeticRandom{game->rng});
    }

    if (!regionalForce(game, 1, enemy, session->armies.front().points))
    {
        return false;
    }

    /* A mobile army deploys on its own edge but retains anchors from the stationary deployment
       grid. */
    if (binary::masked(battleRegion(*session)->mobileKind, regiment_record::mobile) != 0)
    {
        const DeploymentZones zones = session->zones;

        if (!deployForce(*session, 1))
        {
            return false;
        }

        session->zones = zones;
    }

    return true;
}

bool musterAi(Game * game, int side)
{
    Session * session = &game->session;
    const int faction = session->armies.at(side).faction;

    if ((faction != faction_id::ork) && (faction != faction_id::imperial))
    {
        return false;
    }

    const Regiment & region = session->regions.at(session->enemyRegion).enemy;
    const Regiment army = aiArmy(game->catalog, region, faction, session->armies.at(side).budget, game->rng);
    const int first = session->count;
    session->armies.at(side).companies = army.companies;

    if (!regionalForce(game, side, &army, session->armies.at(side).budget) ||
        !deployForce(*session, side, &game->rng, game->sharedTurn != 0))
    {
        return false;
    }

    for (Unit & unit : std::span{session->units}.first(session->count).subspan(first))
    {
        unit.id = UnitId{game->nextUnitId++};
    }

    session->enemyRegion = (drawAt(&game->rng, "quick_menu:2") % mapCount) + 1;
    return true;
}

bool startSkirmish(Game * game)
{
    Session * session = &game->session;
    session->viewer = firstHuman(*session);

    for (int i = 0; i < session->count; i++)
    {
        scatterSquadMembers(game->session, session->units.at(i), CosmeticRandom{game->rng});
    }

    return battle_view::start(game);
}

bool prepareArmies(Game & game, int side)
{
    for (; side < game.session.armyCount; side++)
    {
        if (isHuman(game.session, side))
        {
            return editArmy(game, side);
        }

        if (!musterAi(&game, side))
        {
            return false;
        }
    }

    return startSkirmish(&game);
}
