#include "fl/battle.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace training_rules
{

constexpr int spriteChoices = 10;
constexpr unsigned ownerMask = 15U;
constexpr int aircraft = 9;
constexpr int heavyVehicle = 6;
constexpr int titan = 7;
constexpr unsigned detachmentParked = 0x200000U;
constexpr unsigned unitParked = 0x600000U;
constexpr int flightClearance = 32;
constexpr int minimumBudget = 250;
constexpr int maximumBudget = 3000;
constexpr int mapCount = 35;
constexpr int initialDifficulty = 50;
constexpr int openingBudget = 1200;
constexpr int trainingRegion = 39;
constexpr int lastCoordinate = 127;
constexpr int captionBytes = 80;
constexpr int openingRegiment = 0x3f3;
constexpr int trainingRegiment = 0x411;
constexpr int openingLeader = 0x3f6;
constexpr int trainingLeader = 0x414;
constexpr int enemyLeader = 0x420;
constexpr int enemyRegiment = 0x41f;
constexpr int visibleRows = 7;
constexpr int captionY = 220;
constexpr int captionShadow = 0x421;
constexpr int buttonX = 300;
constexpr int buttonY = 240;
constexpr unsigned unavailable = 0x380000U;
constexpr unsigned spentDetachment = 0x80U;
constexpr int targetPointer = 9;
constexpr int mapTickMs = 250;
constexpr int deployTickMs = 10;

} // namespace training_rules

const DetachmentCard * findDetachmentCard(const Catalog * catalog, int key)
{
    for (const auto & item : std::span{catalog->detachmentCards, catalog->detachmentCardCount})
    {
        if (item.key == key)
        {
            return &item;
        }
    }

    return nullptr;
}

/* After fifty misses scan in file order, then broaden the faction mask. Recycle the pool
   once before using the fallback. */
std::array<char, record_size::rosterNameBytes>
chooseName(Random * rng, Reader pool, storage::Buffer<uint8_t> & used, uint32_t mask)
{
    constexpr auto recordBytes = record_size::detachmentLeaderBytes;
    constexpr std::array<char, record_size::rosterNameBytes> fallback{"Eberhardt"};
    constexpr size_t randomAttempts = 50;
    const size_t count = pool.left / recordBytes;

    if ((count == 0) || (count > used.view().size()))
    {
        return fallback;
    }

    const std::span records{pool.p, pool.left};
    bool recycled = false;

    for (;;)
    {
        for (size_t i = 0; i < randomAttempts + count; i++)
        {
            const size_t j = i < randomAttempts ? drawAt(rng, "add_detachment:1") % count : i - randomAttempts;
            const auto row = records.subspan(recordBytes * j, recordBytes);
            Reader record = {.p = row.data(), .left = row.size(), .failed = false};

            if ((used.at(j) == 0U) && ((dword(&record) & mask) != 0U))
            {
                used.at(j) = 1;
                return text::field<record_size::titleBytes>(row.last(record_size::titleBytes));
            }
        }

        constexpr uint32_t firstFaction = 0x0f000000U;
        constexpr uint32_t secondFaction = 0xf0000000U;
        constexpr uint32_t otherFactions = 0x00ff0000U;
        uint32_t broad = otherFactions;

        if ((mask & firstFaction) != 0U)
        {
            broad = firstFaction;
        }
        else if ((mask & secondFaction) != 0U)
        {
            broad = secondFaction;
        }

        if (mask == broad)
        {
            if (recycled)
            {
                return fallback;
            }

            std::ranges::fill(used.view().first(count), 0);
            recycled = true;
        }

        mask = broad;
    }
}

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

        session->local.at(detachment) = card;
        session->localDetachmentSlot.at(detachment++) = i + 1;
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
    storage::Buffer<uint8_t> used;

    if ((count != 0U) && (count * record_size::detachmentLeaderBytes == reader.left))
    {
        used.allocate(count);
    }

    const bool ok = static_cast<bool>(used);

    for (int i = 0; ok && (i < 4) && (session->local.at(i) != nullptr); i++)
    {
        const DetachmentCard * card = session->local.at(i);
        const auto name = chooseName(&game->rng, reader, used, card->type_mask);
        text::write(session->roster.front().names.at(i), "%s", name.data());
    }

    file = {};
    return ok;
}

} // namespace

/* The lowest roll gets the leader slot. */
void makeSquad(Unit * unit, Random * rng)
{
    int lowest = 0;
    const int children = squadSize(unit->unitType) - 1;

    for (int i = 0; i < children; i++)
    {
        unit->rolls.at(i) = 1 + (drawAt(rng, "roll_sprite:1") % training_rules::spriteChoices);

        if (unit->rolls.at(i) < unit->rolls.at(lowest))
        {
            lowest = i;
        }
    }

    unit->rolls.at(4) = 1 + (drawAt(rng, "roll_sprite:1") % training_rules::spriteChoices);

    if (unit->rolls.at(4) <= unit->rolls.at(lowest))
    {
        return;
    }

    const uint8_t best = unit->rolls.at(lowest);
    unit->rolls.at(lowest) = unit->rolls.at(4);
    unit->rolls.at(4) = best;
}

void ownerVisibility(Session * session, unsigned sides)
{
    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);
        const unsigned owner = binary::bit(unit->side);

        if ((sides & owner) != 0U)
        {
            unit->flags = (unit->flags & ~training_rules::ownerMask) | owner;
        }
    }
}

/* A negative capacity is a base plus a seeded D6. Only Titans own a mutable copy of the
   weapon banks. */
void equipUnit(Unit * unit, Random * rng)
{
    const UnitType * unitType = unit->unitType;
    const unsigned kind = (unitType->flags >> 4U) & 15U;

    if (kind == training_rules::aircraft)
    {
        unit->flags |= unit_flag::aircraft;
    }

    if ((kind != 4) && (kind != training_rules::heavyVehicle) && (kind != training_rules::titan))
    {
        return;
    }

    unit->flags |= unit_flag::shielded;
    unit->capacity = binary::signExtend(unitType->capacity);

    if (unit->capacity < 0)
    {
        const char * site = kind == training_rules::titan ? "make_titan:1" : "make_shielded:1";
        unit->capacity = 1 - unit->capacity + (battleDrawAt(rng, site) % board::dieSides);
    }

    if (kind != training_rules::titan)
    {
        return;
    }

    unit->flags |= unit_flag::titan;

    for (int i = 0; std::cmp_less(i, unitType->count); i++)
    {
        unit->mounted.at(i) = unitType->weapon.at(i);
        unit->quantity.at(i) = binary::signExtend(unitType->first.at(i));
    }
}

namespace
{

void positionUnit(const Regiment::Strip * strip,
                  const Session * session,
                  const Position & anchor,
                  int & offset,
                  int first,
                  int j,
                  Unit * unit)
{
    unit->position = (strip != nullptr) ? strip->at(j) : Position{.x = 0, .y = -2, .facing = 1};

    /* A short regional strip still creates the trailing units.
       The unused grid cell retains the detachment's constructor heading. */
    if ((strip != nullptr) && (unit->position.y == -2))
    {
        unit->position.facing = anchor.facing;
    }

    if (session->count != first + 1)
    {
        offset += ((unit->unitType->flags & unit_type_flag::wide) != 0U) ? 4 : 2;
    }

    unit->formation_x = static_cast<int16_t>((strip != nullptr) ? strip->at(j).x - anchor.x : offset);
    unit->formation_y = static_cast<int16_t>((strip != nullptr) ? strip->at(j).y - anchor.y : 0);
}

} // namespace

void addDetachment(Game * game, const DetachmentCard * card, int detachment, const Regiment::Strip * strip)
{
    Session * session = &game->session;
    const int side = (strip != nullptr) ? 1 - session->owner : session->owner;

    if (side != 0)
    {
        session->opponent.at(detachment) = card;
    }
    else
    {
        session->local.at(detachment) = card;
    }

    const Position anchor = (strip != nullptr) ? strip->front() : Position{.x = 0, .y = -2, .facing = 0};
    session->anchors.at(side).at(detachment) = anchor;
    int offset = 0;
    const int first = session->count;
    int points = 0;

    for (int j = 0; j < card->count; j++)
    {
        /* The campaign retains the card's nominal order. Only marked
           slots allocate units, consume sprite draws and add points. */
        if ((strip == nullptr) && (session->force_count != 0) &&
            ((session->roster.at(side).live.at(detachment) & regiment_field::unitBit(j)) == 0U))
        {
            continue;
        }

        Unit * unit = &session->units.at(session->count++);
        unit->unitType = card->unitTypes.at(j);
        points += unit->unitType->price;
        unit->target = -1;
        unit->detachment = detachment;
        unit->side = side;
        positionUnit(strip, session, anchor, offset, first, j, unit);
        unit->flags = binary::bit(unit->side);
        equipUnit(unit, &game->rng);

        /* Retain the strip anchor but construct strike craft on the off-map row, above its
           terrain. */
        if (((unit->flags & unit_flag::aircraft) != 0U) && ((unit->unitType->flags & unit_type_flag::strikeCraft) != 0U))
        {
            session->detachmentFlags.at(side).at(detachment) |= training_rules::detachmentParked;
            unit->flags |= training_rules::unitParked;
            unit->position.x = 0;
            unit->position.y = -2;
            unit->formation_x = static_cast<int16_t>(-anchor.x);
            unit->formation_y = static_cast<int16_t>(-2 - anchor.y);
            const Cell * cell = mapCell(&session->map, 0, -2);
            unit->flight_floor = (cell != nullptr) ? binary::masked(cell->feature, board::heightMask) : 0;
            unit->altitude = unit->flight_floor + training_rules::flightClearance;

            unit->altitude = std::max(unit->altitude, board::cruiseAltitude);
        }

        if (squadSize(unit->unitType) > 1)
        {
            unit->flags |= unit_flag::squad;
            makeSquad(unit, &game->rng);
        }
    }

    /* Count linked units before casualties. The detachment total also includes empty strategic
       slots. */
    session->baseline.at(side).at(detachment) = static_cast<int16_t>((points != 0) ? points : 1);
    session->vacancies.at(side).at(detachment) = card->count - (session->count - first);

    if (strip == nullptr)
    {
        if (side != 0)
        {
            session->enemy_points += points;
        }
        else
        {
            session->points += points;
        }
    }
}

/* Imperial computers translate regional detachment cards before pricing them. Unmapped
   slots are skipped without consuming a strip. */
namespace
{

const DetachmentCard * imperialCard(const Catalog * catalog, int key)
{
    static constexpr std::array<std::pair<int, int>, 36> pairs = {
        {
            {13159, 11100}, {13140, 11110}, {13106, 11116}, {13154, 11162}, {13148, 11163}, {13158, 11166},
            {13152, 11169}, {13156, 11170}, {13150, 11175}, {13108, 11150}, {13136, 11158}, {13138, 11160},
            {13134, 11120}, {13162, 11118}, {13122, 11122}, {13124, 11124}, {13126, 11134}, {13128, 11138},
            {13130, 11130}, {13132, 11157}, {13120, 11126}, {13118, 11124}, {13110, 11136}, {13112, 11128},
            {13144, 11104}, {13160, 11106}, {13142, 11102}, {13116, 11148}, {13146, 11108}, {13104, 11132},
            {13161, 11153}, {13163, 11155}, {13114, 11146}, {13166, 11146}, {13170, 11152}, {13164, 11154},
        },
    };

    for (const auto & [ork, imperial] : pairs)
    {
        if (ork == key)
        {
            return findDetachmentCard(catalog, imperial);
        }
    }

    return nullptr;
}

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
    int floor = training_rules::minimumBudget;

    if ((session->flags & match_flag::quickBattle) == 0)
    {
        constexpr int normal = 100;
        constexpr int increment = 250;
        const int tier = 1 + static_cast<int>(session->difficulty >= normal) + static_cast<int>(session->difficulty > normal);
        floor = tier * increment;

        if (session->enemy_region == board::fortress)
        {
            floor *= 2;
        }
    }

    const int points = budget < floor ? floor : budget;
    const bool imperial = ((session->flags & match_flag::quickBattle) != 0) && (session->faction.at(1) == 1700);

    for (int i = 0; i < enemy->detachmentCount; i++)
    {
        const DetachmentCard * card =
            imperial ? imperialCard(&game->catalog, enemy->keys.at(i)) : findDetachmentCard(&game->catalog, enemy->keys.at(i));

        if ((card == nullptr) && imperial)
        {
            continue;
        }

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

        if (!imperial && std::cmp_not_equal(enemy->strength.at(i), card->count))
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

bool regionalForce(Game * game, const Regiment * enemy, int budget)
{
    Session * session = &game->session;
    std::array<int, map_limits::detachmentSlots> indices{};
    int spent = 0;
    const int count = deploymentCards(game, enemy, budget, indices);
    const bool imperial = ((session->flags & match_flag::quickBattle) != 0) && (session->faction.at(1) == 1700);

    for (int strip = 0; strip < count; strip++)
    {
        const int i = indices.at(strip);
        const DetachmentCard * card =
            imperial ? imperialCard(&game->catalog, enemy->keys.at(i)) : findDetachmentCard(&game->catalog, enemy->keys.at(i));
        const auto & cells = enemy->strips.at(strip);

        if (session->force_count != 0)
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
                    (mapCell(&session->map, cells.at(j).x, cells.at(j).y) == nullptr))
                {
                    return false;
                }
            }
        }

        session->detachmentCompany.at(1 - session->owner).at(i) = enemy->company.at(i);

        if (session->owner != 0)
        {
            session->localDetachmentSlot.at(i) = enemy->slots.at(i);
        }
        else
        {
            session->enemyDetachmentSlot.at(i) = enemy->slots.at(i);
        }

        addDetachment(game, card, i, &cells);
        spent += card->price;
    }

    if (session->owner != 0)
    {
        session->points = spent;
    }
    else
    {
        session->enemy_points = spent;
    }

    return spent > 0;
}

bool trainingForces(Game * game, const Regiment * enemy)
{
    Session * session = &game->session;

    /* On a counterattack the computer builds first, against the empty player's minimum budget.
       Both armies auto-place. */
    if ((session->flags & match_flag::defense) != 0)
    {
        session->owner = 1;
        session->faction.front() = faction_id::ork;
        session->faction.at(1) = faction_id::imperial;
        const CampaignForce * force = &session->forces.at(session->force_index);
        session->roster.at(1) = force->roster;
        session->companies.front() = enemy->companies;
        session->companies.at(1) = force->companies;
        session->local.fill(nullptr);

        if (!regionalForce(game, enemy, 0) || !deployForce(session, 0))
        {
            return false;
        }

        for (int i = 0; i < session->count; i++)
        {
            scatterSquadMembers(&session->units.at(i), &game->rng);
        }

        session->selected = session->count;

        for (int i = 0; (i < board::detachmentSlots) && (force->cards.at(i) != nullptr); i++)
        {
            session->detachmentCompany.at(1).at(i) = force->company.at(i);
            session->enemyDetachmentSlot.at(i) = force->slots.at(i);
            addDetachment(game, force->cards.at(i), i, nullptr);
        }

        if ((session->selected == session->count) || !deployForce(session, 1))
        {
            return false;
        }

        for (int i = session->selected; i < session->count; i++)
        {
            scatterSquadMembers(&session->units.at(i), &game->rng);
        }

        return true;
    }

    for (int i = 0; (i < board::detachmentSlots) && (session->local.at(i) != nullptr); i++)
    {
        addDetachment(game, session->local.at(i), i, nullptr);
    }

    if (!deployTraining(session))
    {
        return false;
    }

    for (int i = 0; i < session->count; i++)
    {
        scatterSquadMembers(&session->units.at(i), &game->rng);
    }

    if (!regionalForce(game, enemy, session->points))
    {
        return false;
    }

    /* A mobile army deploys on its own edge but retains anchors from the stationary deployment
       grid. */
    if (binary::masked(battleRegion(session)->mobile_kind, regiment_field::mobile) != 0)
    {
        const Rect zone = session->zone;
        const int facing = session->zone_facing;

        if (!deployForce(session, 1))
        {
            return false;
        }

        session->zone = zone;
        session->zone_facing = facing;
    }

    return true;
}

} // namespace

bool startSkirmish(Game * game)
{
    Session * session = &game->session;

    if (session->hotseat)
    {
        session->owner = 0;

        for (int i = 0; i < session->count; i++)
        {
            scatterSquadMembers(&session->units.at(i), &game->rng);
        }

        return startBattle(game);
    }

    if (((session->faction.at(1) != faction_id::ork) && (session->faction.at(1) != faction_id::imperial)) ||
        (session->enemy_budget > training_rules::maximumBudget))
    {
        return false;
    }

    const Regiment * army = &session->regions.at(session->enemy_region).enemy;
    const int first = session->count;
    session->companies.at(1) = army->companies;

    if (!regionalForce(game, army, session->enemy_budget) || !deployForce(session, 1))
    {
        return false;
    }

    for (int i = first; i < session->count; i++)
    {
        session->units.at(i).id = UnitId{game->nextUnitId++};
        scatterSquadMembers(&session->units.at(i), &game->rng);
    }

    session->enemy_region = (drawAt(&game->rng, "quick_menu:2") % training_rules::mapCount) + 1;

    for (int i = 0; i < session->count; i++)
    {
        scatterSquadMembers(&session->units.at(i), &game->rng);
    }

    return startBattle(game);
}

bool loadSessionRegions(Game * game)
{
    Session * session = &game->session;
    session->region_file = {};
    session->region_count = 0;
    memset(session->regions.data(), 0, sizeof session->regions);
    memset(session->regiment.data(), 0, sizeof session->regiment);

    if (!readAsset(game->root, "dat/cmpopn.dat", &session->region_file))
    {
        return false;
    }

    Reader records = {.p = session->region_file.bytes, .left = session->region_file.size, .failed = false};

    if (!readRegions(&records, session->regions, &game->rng, &game->catalog) || (records.left != 0U))
    {
        return false;
    }

    session->region_count = map_limits::regionCount;
    return true;
}

namespace
{

bool beginPreset(Game * game, bool opening)
{
    Session * session = &game->session;

    if (!opening)
    {
        session->difficulty = training_rules::initialDifficulty;
    }

    session->owner = 0;
    session->budget = opening ? 0 : training_rules::openingBudget;
    session->side = faction_id::imperial;
    session->flags = (opening ? match_flag::opening : match_flag::tutorial) | match_flag::deployment;
    session->enemy_region = opening ? 0 : training_rules::trainingRegion;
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
        if ((region->objectives.at(i).front() > training_rules::lastCoordinate) ||
            (region->objectives.at(i).at(1) > training_rules::lastCoordinate))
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
    playMovie(game, "video/Scene1.smk");
    return beginPreset(game, true);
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
    session->saved_army = old->saved_army;
    session->reserves = old->reserves;
    session->reserve_detachments = old->reserve_detachments;
    session->force_count = old->force_count;
    session->force_index = old->force_index;
    session->forces = old->forces;
    const bool defending = (session->flags & match_flag::defense) != 0;

    if (!defending)
    {
        session->forces.at(session->force_index).actions--;
    }

    session->region_count = old->region_count;
    memcpy(session->regions.data(), old->regions.data(), sizeof session->regions);
    memcpy(session->regiment.data(), old->regiment.data(), sizeof session->regiment);
    session->roster.front() = old->roster.front();
    session->companies.front() = old->companies.front();
    memcpy(session->report.labels.data(), old->report.labels.data(), sizeof session->report.labels);
    session->local = old->local;
    memcpy(session->detachmentCompany.front().data(),
           old->detachmentCompany.front().data(),
           sizeof session->detachmentCompany.front());
    memcpy(session->localDetachmentSlot.data(), old->localDetachmentSlot.data(), sizeof session->localDetachmentSlot);
    bool ok = loadMap(game->root, target->map.data(), &session->map);

    for (unsigned i = 0; ok && (i < target->objective_count); i++)
    {
        ok = mapCell(&session->map,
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

    ok = ok && trainingForces(next, &field->enemy) && trainingResources(next);

    if (ok)
    {
        session->region_file = std::move(old->region_file);
        session->strategicMap = std::move(old->strategicMap);

        if (!defending)
        {
            session->strategicMap->actions--;
        }

        endTraining(game);

        for (int i = 0; i < session->count; i++)
        {
            session->units.at(i).id = UnitId{game->nextUnitId++};
        }

        game->session = std::move(*session);
        game->rng = next->rng;
        game->screen = Screen::Training;
    }
    else
    {
        endTraining(next);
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
    session->flags = old->flags | match_flag::deployment;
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
    session->enemy_region = region;
    session->zoom = board::fullZoom;
    session->saved_session = old->saved_session;

    /* The fixed-size path survives a change of battlefield. The new
       filename overwrites only the bytes through its terminator. */
    return prepareRegionalBattle(game, region, old, target, next, session);
}

bool trainingResources(Game * g)
{
    Session * session = &g->session;
    Asset res;

    if (!readAsset(g->root, "spmarine.res", &res))
    {
        return false;
    }

    std::array<char, training_rules::captionBytes> text{};
    bool ok = loadDeployment(g, res.asFile());

    if (ok && !session->restored)
    {
        const Reader names = resource(res.asFile(), "PreGenStr");
        const bool opening = (session->flags & match_flag::opening) != 0;
        ok = ((session->force_count != 0) ||
              (message(names,
                       opening ? training_rules::openingRegiment : training_rules::trainingRegiment,
                       session->regiment.data(),
                       sizeof session->regiment) &&
               message(names,
                       opening ? training_rules::openingLeader : training_rules::trainingLeader,
                       session->company.at(1).data(),
                       sizeof session->company.at(1)))) &&
             message(names,
                     training_rules::enemyLeader,
                     session->commander.at(session->owner).data(),
                     sizeof session->commander.front()) &&
             message(names,
                     training_rules::enemyRegiment,
                     session->commander.at(1 - session->owner).data(),
                     sizeof session->commander.at(1)) &&
             message(resource(res.asFile(), "AnnBriefStr"), 1, text.data(), sizeof text) &&
             (strncmp(text.data(), "%s", 2) == 0);
        strcpy(session->company.front().data(), "1");

        if (ok)
        {
            const auto commander = session->commander.at(session->owner);
            ok = snprintf(session->caption.data(), session->caption.size(), "%s%s", commander.data(), &text.at(2)) >= 0;
        }
    }

    res = {};

    if (!ok)
    {
        return false;
    }

    if (!imageLoad(g->root, "tga/batt_1.tga", &session->announcement, true) ||
        !imageLoad(g->root, "tga/setup.tga", &session->setup, true) ||
        !imageLoad(g->root, session->side == faction_id::ork ? "tga/or1.tga" : "tga/im1.tga", &session->wallpaper, true))
    {
        return false;
    }

    /* A resumed hotseat game bypasses the editor that would normally
       retain the first player's dialog background for handovers. */
    if (session->hotseat && session->restored &&
        !imageLoad(g->root,
                   session->faction.front() == faction_id::ork ? "tga/or1.tga" : "tga/im1.tga",
                   &session->first_wallpaper,
                   true))
    {
        return false;
    }

    return loadSprites(g);
}

void endTraining(Game * game)
{
    Session * s = &game->session;
    /* Leaving deployment releases the heap-backed resources. The last
       session parameters and grid dimensions remain visible at the menu. */
    const int difficulty = s->difficulty;
    const int budget = s->budget;
    const int side = s->side;
    constexpr unsigned deployment = 8U;
    const int flags = static_cast<int>(s->flags & ~deployment);
    const int width = s->map.width;
    const int height = s->map.height;
    const int round = s->round;
    const int stage = s->stage;
    const bool leaveDefense = (game->screen == Screen::Leave) && (binary::masked(flags, 0x40U) != 0);
    const int viewer = s->strategicMap || leaveDefense ? s->owner : 0;
    const int phase = leaveDefense ? s->turn : 0;
    const bool retain = (game->screen == Screen::Leave) && (binary::masked(flags, 2U) != 0) && !s->restored;
    bool needsHover = s->battle && (s->resumed_loop || s->battle->refresh_hint || s->battle->await_hover ||
                                    (s->restored && (binary::masked(flags, 2U) == 0) && (s->battle->fallen_count != 0)));

    if (!s->battle && (binary::parity(flags) != 0))
    {
        needsHover = true;
    }

    endBattle(game);
    const int lastPending = s->last_pending;
    s->deploy_timer.cancel();
    s->overview_timer.cancel();
    freePages(s);
    s->reset(retain);
    s->difficulty = difficulty;
    s->budget = budget;
    s->side = side;
    s->flags = flags;
    s->round = round;
    s->stage = stage;
    s->owner = viewer;
    s->turn = phase;
    s->last_pending = lastPending;
    s->map.width = width;
    s->map.height = height;
    game->screen = Screen::Menu;
    game->hover = needsHover ? -1 : -2;

    if (binary::masked(flags, 2U) != 0)
    {
        for (int i = 0; i < training_rules::visibleRows; i++)
        {
            const Rect rect = game->buttons.at(i).rect;

            if ((game->x >= rect.x) && (game->x < rect.x + rect.w) && (game->y >= rect.y) && (game->y < rect.y + rect.h))
            {
                game->focus = i;

                if (needsHover)
                {
                    game->hover = i;
                }
            }
        }
    }

    game->notice.front() = 0;
    game->pressed = 0;
}

void drawTraining(Game * game)
{
    Surface * out = &game->surface;
    Session * session = &game->session;

    if ((game->screen == Screen::Training) || (game->screen == Screen::AiTurn) || (game->screen == Screen::HumanTurn))
    {
        blit(out, &session->announcement, 0, 0, 0, false);
        const int x = (canvas::width / 2) - (textWidth(game->font.asFile(), session->caption.data()) / 2);
        /* Shaded edge pixels overlap, so the clockwise order is visible. */
        static constexpr std::array<int, 4> dx = {{0, 1, 0, -1}};
        static constexpr std::array<int, 4> dy = {{-1, 0, 1, 0}};

        for (int i = 0; i < 4; i++)
        {
            paintText(out,
                      game->font.asFile(),
                      session->caption.data(),
                      x + dx.at(i),
                      training_rules::captionY + dy.at(i),
                      training_rules::captionShadow);
        }

        paintText(out, game->font.asFile(), session->caption.data(), x, training_rules::captionY, palette::light);
        blit(out,
             &game->answers.front().art,
             (game->pressed != 0) ? 2 : 1,
             training_rules::buttonX,
             training_rules::buttonY,
             false);
        return;
    }

    if (session->battle)
    {
        drawBattle(game);
    }
    else
    {
        drawDeployment(game);
    }
}

namespace
{

bool handleTrainingExit(Game * game, Input input)
{
    if ((input.type == EventType::Quit) || ((input.type == EventType::Key) && (input.key == key_code::escape)))
    {
        endTraining(game);

        if (input.type == EventType::Quit)
        {
            game->screen = Screen::Confirm;
        }

        return true;
    }

    return false;
}

void restoreOccupancy(Session & session)
{
    // Route searches strip map tags. Restore occupancy before accepting orders.
    for (auto & unit : std::span{session.units}.first(session.count))
    {
        unit.stripped = false;

        if (unit.route.turning && (unit.route.count != 0) && !unit.route.active)
        {
            unit.reserved = false;
        }
    }
}

bool advanceTrainingTurn(Game * game, Session * session)
{
    if ((session->turn == session->owner) || session->hotseat)
    {
        /* The outgoing player still owns the announcement
           and autosave. Only acknowledgement changes viewer. */
        const bool keepMarker = (game->shared_turn != 0) && (session->owner == session->turn) &&
                                !session->battle->no_selection && (session->battle->marker_time >= 0);
        const auto previous = session->selected;

        if (session->owner != session->turn)
        {
            session->departures_count = 0;
        }

        session->owner = session->turn;

        restoreOccupancy(*session);
        session->battle->no_selection = true;

        for (int i = 0; i < session->count; i++)
        {
            const Unit * candidate = &session->units.at(i);

            if ((candidate->side != session->owner) || ((candidate->flags & training_rules::unavailable) != 0U) ||
                ((game->shared_turn != 0) && ((session->detachmentFlags.at(candidate->side).at(candidate->detachment) &
                                               training_rules::spentDetachment) != 0U)) ||
                ((candidate->movement == 0) && (candidate->uses == 0)))
            {
                continue;
            }

            session->selected = i;
            session->battle->no_selection = false;
            break;
        }

        if (keepMarker && !session->battle->no_selection)
        {
            // Win32 clears the active unit but keeps the marker started
            // after autosaving. It attaches at its offset from the new unit.
            const auto from = session->units.at(previous).position;
            const auto to = session->units.at(session->selected).position;
            session->battle->marker_dx = (from.x - to.x) * board::tilePixels;
            session->battle->marker_dy = groundY(&session->map, from) - groundY(&session->map, to);
        }
        else
        {
            session->battle->marker_time = -1;
            session->battle->marker_dx = session->battle->marker_dy = session->battle->marker_dz = 0;
        }

        session->pointer = training_rules::targetPointer;
        session->battle->hide_hint = true;
        session->battle->await_hover = true;

        if (!panelHover(game))
        {
            session->battle->key_hover = 0;
        }

        if (session->battle->no_selection)
        {
            requestEndTurn(game);
            return true;
        }

        session->battle->bank = weapon_bank::selection(session->units.at(session->selected).uses);
        session->battle->range = 0;
        chooseTarget(session, &session->units.at(session->selected), false);
        selectionSound(game, &session->units.at(session->selected), true);
        followUnit(game, &session->units.at(session->selected), true);
        updateRange(session);
    }

    return false;
}

} // namespace

namespace
{

void handleTrainingButton(Game * game, Input input, Session * session)
{
    if ((game->screen == Screen::Training) || (game->screen == Screen::AiTurn) || (game->screen == Screen::HumanTurn))
    {
        const bool onButton = (game->x >= 300) && (game->x < 340) && (game->y >= 240) && (game->y < 280);

        if (input.type == EventType::Down)
        {
            game->pressed = static_cast<int>(onButton);
        }

        if (((input.type == EventType::Key) && (input.key == key_code::enter)) ||
            ((input.type == EventType::Up) && (game->pressed != 0) && onButton))
        {
            clickSound(game);

            if (session->battle)
            {
                game->hover_tick = game->now;
                game->pressed = 0;
                session->battle->pending = field_action::idle;
                session->battle->repaint = true;
                game->screen = Screen::Battle;

                if (advanceTrainingTurn(game, session))
                {
                    return;
                }

                return;
            }

            session->strategicMap.reset();
            game->screen = Screen::Deploy;
            game->timers.schedule(session->overview_timer, &session->map, training_rules::mapTickMs, game->now);

            for (int i = 0; i < session->count; i++)
            {
                scatterSquadMembers(&session->units.at(i), &game->rng);
            }

            game->timers.schedule(session->deploy_timer, session, training_rules::deployTickMs, game->now);
            const Position selected = session->units.at(session->selected).position;
            selectionSound(game, &session->units.at(session->selected), false);
            centerView(session, selected.x, selected.y);
            boundView(session);
            game->pressed = 0;
            deploymentInput(game, Input{.type = EventType::Move, .x = game->x, .y = game->y});
        }

        if (input.type == EventType::Up)
        {
            game->pressed = 0;
        }
    }
}

} // namespace

void trainingInput(Game * game, Input input)
{
    Session * session = &game->session;

    if (game->screen == Screen::Deploy)
    {
        deploymentInput(game, input);
        return;
    }

    if (handleTrainingExit(game, input))
    {
        return;
    }

    if ((input.type == EventType::Move) || (input.type == EventType::Down) || (input.type == EventType::Up))
    {
        game->x = input.x;
        game->y = input.y;
    }

    handleTrainingButton(game, input, session);
}

namespace
{

void tickMember(Unit * unit, int i, int dir, bool covered, int elapsed)
{
    const UnitArt * art = memberArt(unit->art, i);
    int length = art->frames.at(dir);

    if (unit->digging)
    {
        length = art->dig_frames;
    }
    else if (covered)
    {
        length = art->cover_frames.at(dir);
    }

    const auto duration = [art, dir, covered, digging = unit->digging](int index)
    {
        if (digging)
        {
            return art->dig.at(index).duration;
        }

        if (covered)
        {
            return art->cover.at(dir).at(index).duration;
        }

        return art->idle.at(art->start.at(dir) + index).duration;
    };
    int frame = unit->pose_frame.at(i);
    int delay = unit->pose_delay.at(i);

    if ((covered || unit->digging) && (frame >= length))
    {
        frame = 0;
    }

    /* Each child finishes its own recoil and retries the idle pose
       with zero elapsed time, independently of the leader. */
    if (delay < 0)
    {
        // The recoil callback reinstalls idle as a new action, starting at step zero.
        frame = 0;
        unit->next_pose.at(i) = false;
        unit->pose_delay.at(i) += elapsed;

        if (unit->pose_delay.at(i) < 0)
        {
            return;
        }

        delay = 0;
    }

    if (delay == 0)
    {
        if (!unit->digging && unit->next_pose.at(i) && (length > 1))
        {
            frame = 1;
        }

        delay = duration(frame) + unit->rolls.at(i);
    }
    else
    {
        delay -= elapsed;
    }

    while (delay <= 0)
    {
        if (++frame >= length)
        {
            frame = 0;
        }

        delay += duration(frame) + unit->rolls.at(i);
    }

    unit->pose_frame.at(i) = frame;
    unit->pose_delay.at(i) = delay;
}

void tickPose(Unit * unit, int elapsed)
{
    constexpr unsigned recoilLock = 0x100U;
    constexpr unsigned lastLaunch = 0x10000000U;
    constexpr unsigned launcherKind = 0x50U;
    constexpr unsigned spentLauncher = 0x180000U;
    constexpr unsigned skipIdle = unit_flag::destroyed | 0x2000U;

    /* The initial delay is zero. Install the recoil frame before charging elapsed time. */
    if (unit->recoil_pending && (((unit->flags & unit_flag::titan) != 0U) || (binary::masked(unit->recoil, recoilLock) != 0)))
    {
        elapsed = 0;
    }

    unit->recoil_pending = false;

    if (unit->recoil != 0)
    {
        unit->recoil_time -= elapsed;
    }

    if ((unit->recoil != 0) && (unit->recoil_time <= 0))
    {
        /* Expendable launchers stay linked for later saves but cease to occupy a tile once the
           third bank recoils. */
        if (((unit->flags & lastLaunch) != 0U) && ((unit->unitType->flags & unit_type_flag::kindMask) == launcherKind))
        {
            unit->flags = (unit->flags & ~lastLaunch) | spentLauncher;
        }

        unit->recoil = unit->recoil_time = 0;
    }

    /* A second shot can pan the camera before its first animation tick.
       Until then the previously installed channels still supply the image. */
    unit->displayed_recoil = unit->recoil;
    unit->displayed_time = unit->recoil_time;
    unit->pose_pending = false;

    if (((unit->flags & skipIdle) != 0U) || unit->route.active || (binary::masked(unit->recoil, recoilLock) != 0))
    {
        return;
    }

    const int dir = board::heading(unit->position.facing);
    const bool infantry = (unit->flags & unit_flag::squad) != 0U;

    /* A multi-channel vehicle's passengers resume their idle sequence
       after recoil too. Vehicles have no per-child delay rolls. */
    if (!infantry && ((unit->flags & unit_flag::titan) == 0U) && (unit->pose_delay.at(4) == 0) &&
        (unit->art->frames.at(dir) <= 1))
    {
        return;
    }

    for (int i = infantry ? 0 : 4; i < board::squadMembers; i++)
    {
        if ((infantry && (unit->rolls.at(i) == 0U)) || (unit->arrived && unit->members.at(i).walking))
        {
            continue;
        }

        const bool covered = infantry && (i == 4 ? unit->covered : unit->child_cover);
        tickMember(unit, i, dir, covered, elapsed);
    }
}

enum class PhaseResult : uint8_t
{
    Continue,
    Stop,
    Handover,
    Vanquished,
};

PhaseResult dispatchPhase(Game * game)
{
    Battle * battle = game->session.battle.get();

    const int bankAction =
        static_cast<int>(static_cast<unsigned>(field_action::firstBank) << (4U * static_cast<unsigned>(battle->bank)));

    if (battle->pending == bankAction)
    {
        battle->pending = field_action::idle;

        if (battle->cell_order)
        {
            fireCell(game, battle->area_focus);
        }
        else
        {
            fireSelected(game, "battle_dispatch:1");
        }

        return PhaseResult::Continue;
    }

    if (battle->pending == field_action::turnEffects)
    {
        pollPulses(game);

        return PhaseResult::Continue;
    }

    if (battle->pending == field_action::withdraw)
    {
        withdrawUnits(game);

        return PhaseResult::Continue;
    }

    if ((battle->pending == field_action::moving) || (battle->pending == field_action::turnToContact))
    {
        pollRoutes(game);

        return PhaseResult::Continue;
    }

    if (battle->pending == field_action::handover)
    {
        if ((game->session.review == 0) || (game->session.turn == game->session.owner) || game->session.hotseat)
        {
            return PhaseResult::Handover;
        }

        playerDialog(game);
        return PhaseResult::Stop;
    }

    if ((game->session.turn == game->session.owner) || game->session.hotseat || (battle->pending != field_action::idle) ||
        battle->thinking)
    {
        return PhaseResult::Continue;
    }

    battle->thinking = true;
    computerOrder(game);

    if (!game->session.battle)
    {
        return PhaseResult::Stop;
    }

    battle->thinking = false;

    if (game->screen == Screen::Vanquished)
    {
        game->screen = Screen::Battle;
        return PhaseResult::Vanquished;
    }

    return PhaseResult::Stop;
}

void releaseContact(Game * game)
{
    Battle * battle = game->session.battle.get();
    releaseMisses(battle);
    const bool complete = battle->pending == field_action::complete;

    if ((battle->pending == field_action::moving) && (game->session.turn == game->session.owner))
    {
        /* Contact ends before the slow route poll, so the departing unit gets no new entering
           marker. */
        battle->marker_time = marker_state::markerAbsent;
        battle->route_preview = true;
        battle->refresh_hint = true;

        /* Existing drive callbacks continue chaining
           until the next turn needs a phase poll. */
        for (int i = 0; i < game->session.count; i++)
        {
            Route * r = &game->session.units.at(i).route;

            if (r->active && !r->turning)
            {
                r->independent = battle->finishing_step = true;
                battle->await_hover = true;
            }
        }
    }

    battle->pending = field_action::idle;
    const bool reacting = battle->reacting;
    battle->reacting = false;

    if (complete || reacting || !snapFire(game, &game->session.units.at(game->session.selected)))
    {
        const Session * session = &game->session;

        if (session->turn != session->owner)
        {
            battle->no_selection = true;
        }
        else if ((complete || reacting) && !battle->no_selection && session->units.at(session->selected).detached)
        {
            /* Sequential play restarts at the first eligible local unit. */
            battle->no_selection = true;
            cycleUnit(game, -1);

            if (battle->no_selection)
            {
                advancePlayer(game);
            }
            else
            {
                battle->refresh_hint = true;
            }
        }
    }
}

void expireDelay(Game * game)
{
    Battle * battle = game->session.battle.get();
    battle->delay = 0;
    bool contact = false;

    for (int i = battle->volley_start; i < battle->shot_count; i++)
    {
        if ((battle->shots.at(i).hits != 0) || (battle->shots.at(i).area != 0) || battle->shots.at(i).lift)
        {
            contact = true;
        }
    }

    if ((battle->pending == field_action::followContact) && (battle->volley_start < battle->shot_count) &&
        (battle->shots.at(battle->volley_start).target >= 0))
    {
        followUnit(game, &game->session.units.at(battle->shots.at(battle->volley_start).target), false);
    }

    if (battle->pending == field_action::focusCell)
    {
        centerView(&game->session, battle->area_focus.x, battle->area_focus.y);
        boundView(&game->session);
        refreshBacking(game);
        battle->pending = field_action::pause;
        constexpr int focusDelayMs = 10000;
        battle->delay = focusDelayMs;
    }
    else if ((battle->pending == field_action::followContact) && contact)
    {
        battle->pending = field_action::waitUnit;
    }
    else
    {
        releaseContact(game);
    }
}

constexpr int markerDurationMs = 450;
void tickMarkers(Game * game, int delta)
{
    Battle * battle = game->session.battle.get();

    if (game->session.painted && (delta > 0) && (battle->marker_time != marker_state::markerAbsent) &&
        (battle->marker_time < markerDurationMs))
    {
        battle->marker_time += delta;
        /* Keep the entering marker during pursuit. On completion it attaches at the unit's current
           pixel position, before this tick's drive step. */
        const Session * s = &game->session;
        const Unit * left = &s->units.at(s->selected);

        if ((battle->marker_time >= markerDurationMs) && (s->turn == s->owner) && left->route.charging && left->route.active &&
            !left->route.turning && ((left->flags & (unit_flag::aircraft | unit_flag::squad)) == 0U))
        {
            battle->marker_dx = (battle->charge_origin.x * board::tilePixels) - left->members.at(4).x;
            battle->marker_dy = groundY(&s->map, battle->charge_origin) - left->members.at(4).y;
        }
    }

    /* Exit SETs advance on scaled animation ticks too. The
       first tick installs their first frame at age zero. */
    for (int i = 0; i < game->session.departures_count; i++)
    {
        int * age = &game->session.departures.at(i).age;

        if (*age < 0)
        {
            *age = 0;
        }
        else if (*age < markerDurationMs)
        {
            *age += delta;
        }
    }
}

void tickTarget(const Game * game, int delta)
{
    Battle * battle = game->session.battle.get();

    if (battle->target_cycles != 0)
    {
        if (battle->target_delay != 0)
        {
            battle->target_delay -= delta;
        }
        else
        {
            battle->target_delay = battle->target_marker.front().duration;
        }

        while (battle->target_delay <= 0)
        {
            battle->target_frame++;

            if (std::cmp_equal(battle->target_frame, game_limits::effectFrames))
            {
                battle->target_frame = 0;

                if ((--battle->target_cycles) == 0)
                {
                    break;
                }
            }

            battle->target_delay += battle->target_marker.at(battle->target_frame).duration;
        }
    }
}

void tickAreas(const Game * game, int delta)
{
    Battle * battle = game->session.battle.get();

    if (battle->fields)
    {
        if (battle->field_delay == 0)
        {
            battle->field_delay = battle->field.front().duration;
        }
        else
        {
            battle->field_delay -= delta;
        }

        while (battle->field_delay <= 0)
        {
            battle->field_frame = 1 - battle->field_frame;
            battle->field_delay += battle->field.at(battle->field_frame).duration;
        }
    }

    for (auto & a : battle->areas)
    {
        if (a.delay == 0)
        {
            a.delay = a.poses.front().duration;
        }
        else
        {
            a.delay -= delta;
        }

        while (a.delay <= 0)
        {
            a.frame = (a.frame + 1) % a.count;
            a.delay += a.poses.at(a.frame).duration;
        }
    }
}

void tickObjectives(Game * game, int delta)
{
    Battle * battle = game->session.battle.get();
    constexpr int unownedFrames = static_cast<int>(game_limits::objectiveFrames);

    for (unsigned i = 0; i < battleRegion(&game->session)->objective_count; i++)
    {
        const int action = game->session.objective_owner.at(i) + 1;

        if (battle->objective_delay.at(i) == 0)
        {
            battle->objective_delay.at(i) = battle->objective.at(action).front().duration;
        }
        else
        {
            battle->objective_delay.at(i) -= delta;
        }

        while (battle->objective_delay.at(i) <= 0)
        {
            battle->objective_frame.at(i) =
                (battle->objective_frame.at(i) + 1) % ((action != 0) ? unownedFrames / 2 : unownedFrames);
            battle->objective_delay.at(i) += battle->objective.at(action).at(battle->objective_frame.at(i)).duration;
        }
    }
}

void tickReturnFlight(Unit & unit, int elapsed)
{
    auto & flight = unit.returning;
    const auto & poses = unit.art->drive.front().at(board::heading(unit.recall_frame));
    flight.delay -= elapsed;

    while ((flight.remaining > 0) && (flight.delay <= 0))
    {
        if (std::cmp_greater_equal(flight.frame, poses.size()) || (poses.at(flight.frame).count == 0))
        {
            flight.frame = 0;
        }

        const Pose & pose = poses.at(flight.frame++);
        constexpr int speed = 4;
        flight.x += board::heading(unit.recall_frame) == board::west ? -speed : speed;
        flight.delay += pose.duration;
        flight.remaining -= speed;
    }
}

void tickUnits(Game * game, int delta)
{
    Battle * battle = game->session.battle.get();

    if (battle->zoom_changed)
    {
        battle->projected_spans = game->session.zoom == 4;
        battle->key_hover = 0;
        battle->zoom_changed = false;
    }

    game->session.painted = true;
    battle->repaint = true;

    if (((battle->pending == field_action::moving) || (battle->pending == field_action::withdraw) || battle->finishing_step) &&
        (delta > 0))
    {
        advanceRoutes(game, delta);
    }

    for (int i = 0; i < game->session.count; i++)
    {
        Unit * unit = &game->session.units.at(i);

        if (unit->returning.remaining > 0)
        {
            tickReturnFlight(*unit, delta);
        }

        if (unit->transfer_action != 0)
        {
            transferTick(game, unit, delta);

            if (unit->transfer_action != 0)
            {
                continue;
            }
        }

        if (!game->picker.owners)
        {
            tickPose(unit, delta);
        }
        else
        {
            const auto previous = unit->pose_frame;
            tickPose(unit, delta);

            if (previous != unit->pose_frame)
            {
                game->picker.changed.at(i) = true;
            }
        }
    }
}

void tickAnimation(Game * game, uint32_t now, int32_t elapsed)
{
    Battle * battle = game->session.battle.get();
    const int delta = static_cast<int>((battle->speed + 1U) * static_cast<uint32_t>(elapsed)) / 2;

    const bool waiting = battle->delay > 0;

    if (waiting)
    {
        battle->delay -= delta;
    }

    if (waiting && (battle->delay <= 0))
    {
        expireDelay(game);
    }

    // The engine gains one step per animation tick, even between orders.
    if ((battle->pending != 0) && !battle->no_selection && (game->session.selected >= 0) &&
        (game->session.selected < game->session.count))
    {
        raiseMotionSound(game, &game->session.units.at(game->session.selected));
    }

    if (game->observeTick != nullptr)
    {
        game->observeTick(now - game->initial_counter, delta);
    }

    battle->turn_pending = false;

    if ((battle->pose_time.front() != 0) || (battle->pose_time.at(1) != 0))
    {
        advanceCloseCombat(game, delta);
    }

    if ((battle->pulse_count != 0) || (battle->push_count != 0) || (battle->shot_count != 0) || (battle->blast_count != 0) ||
        (battle->trail_count != 0) || (battle->smoke_count != 0) || (battle->cloud_count != 0) ||
        (battle->secondary_count != 0) || (battle->burning != 0) || !battle->leaks.empty() || !battle->shields.empty() ||
        (battle->recorded_count < battle->fallen_count))
    {
        advanceProjectiles(game, delta);

        if ((battle->shot_count == 0) && (battle->blast_count == 0) && (battle->pending == field_action::waitUnit))
        {
            battle->pending = field_action::pause;
            constexpr int pauseMs = 750;
            battle->delay = pauseMs;
        }
    }

    tickMarkers(game, delta);
    tickTarget(game, delta);
    tickAreas(game, delta);
    tickObjectives(game, delta);
    tickUnits(game, delta);
}

void idleHover(Game * game)
{
    Battle * battle = game->session.battle.get();

    /* An idle hover can pick a disembarking squad during
       its walk, before the next host presentation. */
    for (int i = 0; i < game->session.count; i++)
    {
        const Unit * f = &game->session.units.at(i);

        if ((((f->transfer_action != 0) && !f->transportId) || f->route.independent) && battle->repaint)
        {
            drawSprites(game);
            break;
        }
    }

    battleInput(
        game,
        Input{.type = EventType::Move, .key = battle->shifted ? pointer_button::pointerShift : 0, .x = game->x, .y = game->y});

    /* Reuse the first idle pick even if movement pans the field beneath a stationary mouse. */
    if (battle->route_preview && (battle->pending == 0))
    {
        battle->route_preview = battle->refresh_hint = false;
    }

    battle->combat_hover = false;
}

void scrollAtEdge(Game & game)
{
    auto & session = game.session;

    if (!game.keyboard_focus || !session.pointerOnMap)
    {
        return;
    }

    const bool strategic = game.screen == Screen::StrategicMap;
    const int nearMargin = strategic ? 4 : 1;
    constexpr int strategicFarMargin = 6;
    const int farMargin = strategic ? strategicFarMargin : 1;
    const int dx = static_cast<int>(game.x >= canvas::width - farMargin) - static_cast<int>(game.x < nearMargin);
    const int dy = static_cast<int>(game.y >= canvas::height - farMargin) - static_cast<int>(game.y < nearMargin);

    if (strategic)
    {
        map_input::scrollStrategicMap(session, dx, dy);
        return;
    }

    if ((game.screen != Screen::Deploy) &&
        ((game.screen != Screen::Battle) || (session.turn != session.owner) || (session.battle->pending != 0)))
    {
        return;
    }

    if ((dx == 0) && (dy == 0))
    {
        session.edgeTicks = 0;
        return;
    }

    if (session.edgeTicks == 1)
    {
        session.edgeTicks++;
        return;
    }

    if (session.edgeTicks == 0)
    {
        session.edgeTicks++;
    }

    const int left = session.left;
    const int top = session.top;
    session.left += dx;
    session.top += dy;
    boundView(&session);

    if (session.battle && ((left != session.left) || (top != session.top)))
    {
        session.battle->picked = false;
        session.battle->repaint = true;
        session.battle->await_hover = true;
    }
}

bool pollHover(Game * game, uint32_t now)
{
    constexpr uint32_t elapsedMask = 0x7fffffffU;
    constexpr uint32_t hoverIntervalMs = 32;
    Battle * battle = game->session.battle.get();

    /* After more than 32 ms of idle time, synthesize a hover. Nested event pumps continue on
       hover. */
    if (((now - game->hover_tick) & elapsedMask) > hoverIntervalMs)
    {
        game->hover_tick = now;

        if ((game->screen == Screen::Battle) && (game->session.turn == game->session.owner) &&
            (battle->await_hover || battle->combat_hover || battle->rejectedOrderHint))
        {
            if (battle->combat_hover && (battle->pending != 0))
            {
                if (!panelHover(game))
                {
                    battle->key_hover = 0;
                }

                constexpr int busyPointer = 9;
                game->session.pointer = busyPointer;
            }
            else if (battle->combat_hover && battle->repaint)
            {
                /* A stepped clock can pan and finish the whole shot
                   before presentation. Pick from the new viewport. */
                battle->refresh_hint = true;
                battle->combat_hover = battle->await_hover = false;
            }
            else
            {
                idleHover(game);
            }
        }

        scrollAtEdge(*game);
        return true;
    }

    return false;
}

bool pollBattle(Game * game, uint32_t now, bool single)
{
    constexpr uint32_t secondMs = 1000;
    const Battle * battle = game->session.battle.get();
    PhaseResult modal = PhaseResult::Continue;
    int32_t elapsed{};

    while (const Timer * timer = game->timers.due(now, elapsed))
    {
        if (timer == &battle->music)
        {
            pollPlaylist(game, static_cast<int>((static_cast<uint32_t>(elapsed) + (secondMs / 2)) / secondMs));
        }
        else if (timer == &battle->animation)
        {
            tickAnimation(game, now, elapsed);
        }
        else if (timer == &battle->phase)
        {
            modal = dispatchPhase(game);

            if (modal == PhaseResult::Stop)
            {
                return true;
            }

            // The phase timer was just reset at this tick. A modal transition
            // drains the remaining callbacks and hover before opening its prompt.
            if (modal != PhaseResult::Continue)
            {
                single = false;
            }
        }

        if (single)
        {
            return true;
        }
    }

    const bool hovered = pollHover(game, now);

    if (modal == PhaseResult::Handover)
    {
        playerDialog(game);
        return true;
    }

    if (modal == PhaseResult::Vanquished)
    {
        game->screen = Screen::Vanquished;
        return true;
    }

    return hovered;
}

void tickDeployment(Session & session, int elapsed)
{
    constexpr int maxStepMs = 1000;
    const int delta = std::clamp(elapsed, 0, maxStepMs);
    session.painted = true;

    for (auto & unit : std::span{session.units}.first(session.count))
    {
        if ((unit.side != session.owner) || (unit.sheet == nullptr))
        {
            continue;
        }

        const int direction = board::heading(unit.position.facing);
        const int members = squadSize(unit.unitType);

        for (int j = 0; j < members; j++)
        {
            const int member = (j + 4) % board::squadMembers;
            const auto & sequence = unit.sheet->sequence(member, direction, unit.covered);
            auto & frame = unit.pose_frame.at(member);
            auto & delay = unit.pose_delay.at(member);

            if (delay == 0)
            {
                delay = sequence.front().duration + unit.rolls.at(member);
                continue;
            }

            delay -= delta;

            while (delay <= 0)
            {
                frame++;

                if (std::cmp_equal(frame, sequence.size()) || (sequence.at(frame).count == 0))
                {
                    frame = 0;
                }

                delay += sequence.at(frame).duration + unit.rolls.at(member);
            }
        }
    }
}

bool pollTimers(Game * game, uint32_t now, bool single)
{
    game->now = now;
    scroll_bar::repeat(*game);

    if ((game->screen == Screen::Battle) || game->picker.owners)
    {
        return pollBattle(game, now, single);
    }

    if ((game->screen == Screen::StrategicMap) || (game->screen == Screen::Deploy))
    {
        pollHover(game, now);
    }

    if ((game->screen != Screen::Deploy) && (game->screen != Screen::Quick) && (game->screen != Screen::Roster))
    {
        return false;
    }

    int32_t elapsed{};
    const Timer * timer = game->timers.due(now, elapsed);

    if (timer == &game->session.deploy_timer)
    {
        tickDeployment(game->session, elapsed);
    }

    return timer != nullptr;
}

} // namespace

void pollGame(Game * game, uint32_t now)
{
    pollTimers(game, now, false);
}

/* With the foreground clock gate held open, each callback advances time.
   A stepped clock instead drains every ready callback at a fixed instant. */
bool pollOnce(Game * game, uint32_t now)
{
    return pollTimers(game, now, true);
}

/* Detachment and movement scoring can deliver up to four events per pump. Only a
   free-running clock advances during nested polls. */
void serviceEvents(Game * game)
{
    for (int i = 0; i < 4; i++)
    {
        if (!pollOnce(game, (game->pollClock != nullptr) ? game->pollClock() : game->now))
        {
            break;
        }
    }
}
