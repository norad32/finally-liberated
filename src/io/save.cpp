#include "fl/battle.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/text.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <span>
#include <string_view>
#include <utility>

namespace slot_rules
{

constexpr int firstRegional = 0x2100;
constexpr int structureNameBytes = 8;
constexpr int routeRuns = 8;
constexpr int mountSlots = 6;
constexpr int pageSlots = 10;
constexpr unsigned emptyDetachment = 0x40U;
constexpr int formationWidth = 16;
constexpr int playerFields = 12;
constexpr int rosterPadding = 8;
constexpr int companyPadding = 14;
constexpr int battleFields = 11;
constexpr int pulsePage = 988;
constexpr int vortexPage = 984;
constexpr int layerCount = 12;
constexpr unsigned layerMask = 0xff00U;
constexpr unsigned channelMask = 31U;
constexpr unsigned driveMask = 0xc000U;
constexpr unsigned invalidRouteFlags = 0x303200U;
constexpr int lastHeading = 7;
constexpr int titan = 7;
constexpr int heavyVehicle = 6;
constexpr int aircraft = 9;
constexpr int variableMount = 1106;
constexpr int launcherKind = 5;
constexpr int launcherUnit = 3122;
constexpr unsigned thirdShot = 0x100U;
constexpr unsigned parkedMask = 0x202000U;
constexpr unsigned variableSpeed = 0x1000U;
constexpr int lastOffensiveStage = 8;
constexpr int standingMode = 16;
constexpr unsigned acted = 0x800000U;
constexpr unsigned extensionMask = 0x1e00U;
constexpr unsigned coveredPose = 0x1000U;
constexpr unsigned spent = 0x80U;
constexpr unsigned detachmentState = 0x200080U;
constexpr unsigned parkedDetachment = 0x200000U;
constexpr int factionSum = 3401;
constexpr int headerFields = 8;
constexpr int maxBudget = 8000;
constexpr int minBudget = 500;
constexpr int computerBudget = 3000;
constexpr int defaultPoints = 1000;
constexpr int defaultMap = 800;
constexpr unsigned customRoster = 18U;
constexpr unsigned wreckVariation = 0x1007U;
constexpr int lastTerrain = 7;
constexpr int maximumHeight = 15;
constexpr int pulseWeapon = 1052;
constexpr int defenseStage = 10;
constexpr int campaignRounds = 4096;
constexpr int siegeRounds = 16;
constexpr int openingRounds = 15;
constexpr int trainingRounds = 11;
constexpr int mapChoices = 8;
constexpr unsigned reinforcedFlag = 16U;
constexpr int objectiveLimit = 16;
constexpr unsigned withdrawMask = 0x90U;
constexpr int withdrawState = 0x90;
constexpr int selectionBytes = 8;
constexpr int fieldUnit = 3120;
constexpr int quickSave = 6;
constexpr int firstSkirmish = 0x1000;
constexpr int pastSkirmish = 0x3000;
constexpr unsigned scenarioMask = 255U;
constexpr int regionLimit = 36;
constexpr int stackedRegion = 0x82;
constexpr int frontier = 34;
constexpr int lastDefenseStage = 17;
constexpr int frontierScenario = 811;
constexpr int defenseScenario = 0x2300;
constexpr int strategicMapWidth = 1226;
constexpr int strategicMapHeight = 714;
constexpr int mapExtent = 128;
constexpr int reserveRegion = 37;
constexpr int mobileGuard = 0x30;
constexpr int rearRegion = 16;
constexpr int campaignDifficulty = 75;
constexpr int reinforced = 16;
constexpr int firstReinforcement = 5;
constexpr int mobileAttack = 0x10;
constexpr unsigned reinforcedMask = 20U;
constexpr int defenseSave = 0x44;
constexpr int reinforcedDefenseSave = 0x54;
constexpr int trainingSave = 132;
constexpr int trainingDifficulty = 50;
constexpr int sessionHeaderBytes = 16;
constexpr int reinforcedSave = 20;
constexpr int pathBytes = 24;
constexpr int reinforcedDefense = 0x50;
constexpr int tutorialFlag = 128;
constexpr unsigned parked = 0x400000U;
constexpr int primaryRecoil = 0x20;
constexpr int secondaryRecoil = 0x40;
constexpr int contact = 0x100;
constexpr int temporaryAttempts = 32768;

} // namespace slot_rules

namespace
{

namespace reg = regiment_field;

namespace save_format
{

constexpr size_t targets = (2 * sizeof(uint32_t)) + game_limits::unlockBytes;
constexpr size_t targetBytes = 3 + sizeof(uint16_t);
constexpr size_t scenario = 89;
constexpr size_t afterScenario = scenario + sizeof(uint16_t);
constexpr int targetStage = 9;
constexpr int initialStrength = 100;
constexpr int regionVersion = 0x410;
constexpr int saveVersion = 1090;
constexpr int sessionBytes = 0x8f7;
constexpr int trainingRegion = 39;

} // namespace save_format

// The final 260 bytes of a session contain the NUL-terminated map path.
using MapPath = std::array<char, game_limits::campaignPathBytes + 1>;
MapPath savedPath(Reader session)
{
    if (session.left < game_limits::campaignPathBytes)
    {
        return {};
    }

    return text::field<game_limits::campaignPathBytes>(std::span{session.p, session.left}.last(game_limits::campaignPathBytes));
}

struct Writer
{
    Asset storage;
    std::span<uint8_t> remaining;
    bool failed{};

    explicit Writer(size_t capacity) noexcept :
        storage{capacity}, remaining{storage.bytes, storage.size}, failed{storage.bytes == nullptr}
    {
    }

    [[nodiscard]] File contents() const noexcept { return {.bytes = storage.bytes, .size = storage.size - remaining.size()}; }
};

void append(Writer * writer, const void * data, size_t n)
{
    if (writer->failed || (n == 0U))
    {
        return;
    }

    if (n > writer->remaining.size())
    {
        writer->failed = true;
        return;
    }

    const auto field = writer->remaining.first(n);

    if (data != nullptr)
    {
        memcpy(field.data(), data, n);
    }
    else
    {
        std::ranges::fill(field, 0);
    }

    writer->remaining = writer->remaining.subspan(n);
}

void put8(Writer * writer, uint8_t v)
{
    append(writer, &v, 1);
}

void put16(Writer * writer, uint16_t v)
{
    put8(writer, v);
    put8(writer, v >> binary::byteBits);
}

void put32(Writer * writer, uint32_t v)
{
    put16(writer, v);
    put16(writer, v >> binary::wordBits);
}

void section(Writer * writer, Reader reader)
{
    if (reader.failed)
    {
        writer->failed = true;
    }
    else
    {
        append(writer, reader.p, reader.left);
    }
}

void writeImportedHeader(Writer * writer, const CampaignForce * force)
{
    Reader reader = force->source;
    const PlayerRoster * army = &force->roster;
    const auto base = reader.read(reg::bytes);

    if (!base)
    {
        writer->failed = true;
        return;
    }

    append(writer, base->data(), reg::cursor);
    put8(writer, army->current_company);
    put8(writer, force->companies);
    append(writer, base->subspan(reg::count + 1).data(), reg::presence - reg::count - 1);
    put8(writer, army->mask);
    put8(writer, storage::at(*base, reg::presence + 1));
    put8(writer, army->region);
    put8(writer, force->actions);
    append(writer, base->subspan(reg::grid).data(), reg::gridBytes);
}

void writeCompanyNames(const Session * session, const CampaignForce * force, Writer * writer, int company)
{
    for (int i = 0; i < 2; i++)
    {
        const char * label = ((force != nullptr) ? force->labels.at(company).at(i) : session->company.at(i)).data();
        const size_t len = strlen(label);
        put8(writer, len);
        append(writer, label, len);
    }
}

void countCompanySlots(int side,
                       const Session * session,
                       const CampaignForce * force,
                       const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                       const std::array<unsigned char, map_limits::detachmentSlots> & companies,
                       int company,
                       unsigned int & mask,
                       unsigned int & detachmentCount)
{
    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if ((cards.at(i) == nullptr) || std::cmp_not_equal(companies.at(i), company))
        {
            continue;
        }

        const int activeSlot = side != 0 ? session->enemyDetachmentSlot.at(i) : session->localDetachmentSlot.at(i);
        const int slot = force != nullptr ? force->slots.at(i) : activeSlot;
        mask |= binary::bit(slot - 1);
        detachmentCount++;
    }
}

void writeDetachments(Writer * writer,
                      const PlayerRoster * army,
                      const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                      const std::array<unsigned char, map_limits::detachmentSlots> & companies,
                      bool quick,
                      bool strategic,
                      int company)
{
    for (int i = 0; i < board::detachmentSlots; i++)
    {
        const DetachmentCard * card = cards.at(i);

        if ((card == nullptr) || std::cmp_not_equal(companies.at(i), company))
        {
            continue;
        }

        const int startingExperience = quick ? card->experience : 1;
        put8(writer, strategic ? army->experience.at(i) : startingExperience);
        put8(writer, quick || strategic ? army->serial.at(i) : i + 1);
        append(writer, army->names.at(i).data(), record_size::titleBytes);
        put8(writer, strategic ? army->strength.at(i) : card->count);
        const unsigned live = strategic ? army->live.at(i) : reg::liveUnits(card->count);
        put8(writer, live >> binary::wordBits);
        put8(writer, live >> binary::byteBits);
        put8(writer, live);
        put16(writer, card->key);
        put8(writer, army->status.at(i));
        put8(writer, army->understrength.at(i));
        put8(writer, army->tail.at(i));
    }
}

void writeCompanies(Writer * writer,
                    const Session * session,
                    int side,
                    const CampaignForce * force,
                    const PlayerRoster * army,
                    bool quick,
                    bool strategic,
                    unsigned present)
{
    const auto & sideCards = side != 0 ? session->opponent : session->local;
    const auto & cards = force != nullptr ? force->cards : sideCards;
    const auto & companies = force != nullptr ? force->company : session->detachmentCompany.at(side);

    for (int company = 0; company < 4; company++)
    {
        if ((present & binary::bit(company)) == 0U)
        {
            continue;
        }

        const auto & leader = quick || strategic ? army->leader.at(company) : session->company_leader;
        unsigned mask = 0;
        unsigned detachmentCount = 0;
        countCompanySlots(side, session, force, cards, companies, company, mask, detachmentCount);

        if ((force != nullptr) && !force->originals.at(company).bytes.empty())
        {
            // Imported padding follows the company, not its previous slot.
            const auto & original = force->originals.at(company);
            auto header = original.bytes;
            header.at(original.header + reg::cursor) = army->current_slot.at(company);
            header.at(original.header + reg::count) = static_cast<uint8_t>(detachmentCount);
            header.at(original.header + reg::companyMask) = static_cast<uint8_t>(mask);
            header.at(original.header + reg::serial) = army->next_serial.at(company);
            append(writer, header.data(), original.header + reg::companyBytes);
            writeDetachments(writer, army, cards, companies, quick, strategic, company);
            continue;
        }

        if (quick)
        {
            put8(writer, 1);
            put8(writer, '1' + company);
            put8(writer, 0);
        }
        else
        {
            writeCompanyNames(session, force, writer, company);
        }

        append(writer, leader.data(), reg::cursor);
        put8(writer, quick || strategic ? army->current_slot.at(company) : 3);
        put8(writer, detachmentCount);
        put32(writer, mask << binary::wordBits);
        append(writer, std::span{leader}.subspan(reg::cursor).data(), reg::leaderTailBytes);
        put8(writer, strategic && (army->next_serial.at(company) != 0U) ? army->next_serial.at(company) : detachmentCount + 1);
        put8(writer, 0);
        put8(writer, -1);

        writeDetachments(writer, army, cards, companies, quick, strategic, company);
    }
}

/* A strategic slot and its tactical list index need not coincide. The strategic grid is
   empty even after deployment. */
void writeRoster(Writer * writer, const Session * session, int side, const CampaignForce * force)
{
    const Reader sideSource = side != 0 ? session->second_army : session->saved_army;
    const Reader source = force != nullptr ? force->source : sideSource;
    const PlayerRoster * army = force != nullptr ? &force->roster : &session->roster.at(side);

    if (source.p != nullptr)
    {
        if (force != nullptr)
        {
            writeImportedHeader(writer, force);
            writeCompanies(writer, session, side, force, army, false, true, army->mask);
        }
        else
        {
            section(writer, source);
        }

        return;
    }

    const bool quick = (session->flags & match_flag::quickBattle) != 0;
    const bool strategic = force != nullptr;
    const int activeCompanies = quick ? session->companies.at(side) : 1;
    const int count = force != nullptr ? force->companies : activeCompanies;
    const unsigned present = quick || strategic ? army->mask : 1;
    append(writer, ((force != nullptr) ? force->name : session->regiment).data(), record_size::titleBytes);
    put8(writer, 0);
    put8(writer, quick || strategic ? army->current_company : 0);
    put8(writer, count);
    put8(writer, 1);
    put32(writer, present << binary::wordBits);
    put8(writer, quick || strategic ? army->region : session->enemy_region);
    put8(writer, (force != nullptr) ? force->actions : 1);

    for (int i = 0; i < board::detachmentSlots * board::unitsPerCard; i++)
    {
        put32(writer, 0);
        put32(writer, -2);
        put32(writer, 0);
        put32(writer, 0);
    }

    writeCompanies(writer, session, side, force, army, quick, strategic, present);
}

void writeSessionHeader(Writer * writer, const Session * session, bool quick)
{
    const Region * region = session->strategicMap ? &session->regions.at(session->enemy_region) : battleRegion(session);
    put32(writer, quick ? session->scenario : region->scenario);
    put32(writer, session->budget);
    put32(writer, session->side);
    put32(writer, session->battle ? session->flags | match_flag::tacticalSave : session->flags);

    if (session->force_count != 0)
    {
        put32(writer, session->scenes_seen);
        put32(writer, session->scenes_requested);
        append(writer, session->unlocks.data(), sizeof session->unlocks);

        if (session->stage >= save_format::targetStage)
        {
            append(writer, session->targets.data(), sizeof session->targets);
            put16(writer, save_format::initialStrength);
        }
        else if (session->saved_session.p != nullptr)
        {
            append(writer, session->saved_session.remaining().subspan(save_format::targets).data(), save_format::targetBytes);
        }
        else
        {
            for (int i = 0; i < 3; i++)
            {
                put8(writer, UINT8_MAX);
            }

            put16(writer, save_format::initialStrength);
        }

        put8(writer, session->stage);
        put8(writer, session->stage >= save_format::targetStage ? session->substep : UINT8_MAX);
        put8(writer, static_cast<uint8_t>(session->victory));
        put8(writer, static_cast<uint8_t>(session->no_leader));
        put16(writer, 0);
        std::array<char, game_limits::campaignPathBytes> path = {};

        if (session->campaign_path.front() != 0)
        {
            memcpy(path.data(), session->campaign_path.data(), sizeof path);
        }
        else if (session->saved_session.p != nullptr)
        {
            memcpy(path.data(), session->saved_session.remaining().last(path.size()).data(), sizeof path);
        }

        text::write(path, "mpp\\%s", region->map.data());
        append(writer, path.data(), sizeof path);
    }
    else if (session->saved_session.p != nullptr)
    {
        section(writer, session->saved_session);
    }
    else
    {
        append(writer, nullptr, save_format::targets);
        const int unset = ((session->flags & match_flag::opening) != 0) ? 255 : 0;

        for (int i = 0; i < 3; i++)
        {
            put8(writer, unset);
        }

        put16(writer, save_format::initialStrength);
        put8(writer, 0);
        put8(writer, unset);
        append(writer, nullptr, 4);
        std::array<char, game_limits::campaignPathBytes> path = {};
        text::write(path, "mpp\\%s", quick ? session->quick_map.data() : region->map.data());
        append(writer, path.data(), sizeof path);
    }
}

void writeRegions(Writer * writer, const Session * session)
{
    for (int i = 0; i < map_limits::regionCount; i++)
    {
        const Region * r = &session->regions.at(i);
        bool transferred = false;

        for (int j = 0; (r->garrison.p != nullptr) && (j < session->force_count); j++)
        {
            if (session->forces.at(j).source.p == r->garrison.p)
            {
                transferred = true;
            }
        }

        if (transferred)
        {
            const size_t start = static_cast<size_t>(r->garrison.p - r->prefix.p);
            const size_t end = start + r->garrison.left;
            append(writer, r->prefix.p, start - 1);
            put8(writer, 0);
            append(writer, r->prefix.remaining().subspan(end).data(), r->prefix.left - end);
        }
        else if ((r->scenario >= slot_rules::firstRegional) && (r->prefix.left >= save_format::afterScenario))
        {
            append(writer, r->prefix.p, save_format::scenario);
            put16(writer, r->scenario);
            append(writer,
                   r->prefix.remaining().subspan(save_format::afterScenario).data(),
                   r->prefix.left - save_format::afterScenario);
        }
        else
        {
            section(writer, r->prefix);
        }

        put8(writer, r->retained_count);

        if (r->resident_defeated)
        {
            /* The defeated force still owns a regiment node and its
               deployment grid. Release its companies and clear presence. */
            append(writer, r->retained.p, reg::count);
            put8(writer, 0);
            append(writer, r->retained.remaining().subspan(reg::count + 1).data(), 3);
            put8(writer, 0);
            append(writer, r->retained.remaining().subspan(reg::presence + 1).data(), reg::bytes - reg::presence - 1);
        }
        else
        {
            section(writer, r->retained);
        }

        if (r->mobile.p != nullptr)
        {
            if ((r->mobile.left < reg::bytes) || (r->retained.left < reg::bytes))
            {
                writer->failed = true;
                return;
            }

            append(writer, r->mobile.p, reg::region);
            put8(writer, i);
            put8(writer, r->mobile_kind);
            append(writer, r->retained.remaining().subspan(reg::grid).data(), reg::gridBytes);
            append(writer, r->mobile.remaining().subspan(reg::bytes).data(), r->mobile.left - reg::bytes);
        }

        section(writer, r->suffix);
    }

    put32(writer, (session->force_count != 0) ? session->force_count : 1);

    if (session->force_count == 0)
    {
        writeRoster(writer, session, 0, nullptr);
    }

    for (int i = 0; i < session->force_count; i++)
    {
        writeRoster(writer, session, 0, &session->forces.at(i));
    }

    put32(writer, session->reserves.records.size());

    for (const auto & company : session->reserves.records)
    {
        append(writer, company.bytes.data(), company.bytes.size());
    }

    put32(writer, session->reserve_detachments.count);
    append(
        writer, session->reserve_detachments.records.data(), game_limits::detachmentBytes * session->reserve_detachments.count);
    put32(writer, session->force_index);
}

void writeSession(Writer * writer, const Game * game)
{
    const Session * session = &game->session;
    const bool quick = (session->flags & match_flag::quickBattle) != 0;
    writeSessionHeader(writer, session, quick);

    put32(writer, game->shared_turn);

    if (quick)
    {
        /* Four presence words precede the tactical records. A computer's regional army appears
           only in the tactical records. */
        for (int side = 0; side < 4; side++)
        {
            const bool human = (side == 0) || ((side == 1) && session->hotseat);
            put32(writer, static_cast<uint32_t>(human));

            if (human)
            {
                writeRoster(writer, session, side, nullptr);
            }
        }

        return;
    }

    put32(writer, session->difficulty);
    put32(writer, save_format::regionVersion);

    writeRegions(writer, session);
}

void writeStructures(Writer * writer, const Map * map)
{
    put16(writer, map->structures);

    /* Prepending each structure on load reverses the list. */
    for (int i = map->structures - 1; i >= 0; i--)
    {
        const Structure * o = &map->objects.at(i);
        append(writer, o->name.data(), slot_rules::structureNameBytes);
        put16(writer, o->x);
        put16(writer, o->y);
        put32(writer, o->cost);
        put32(writer, o->ruin_cost);
        put32(writer, o->damage);
        put8(writer, o->flags);
        put32(writer, o->collapse_set);
        put32(writer, o->collapse_action);
        put8(writer, o->resistance);
    }
}

int mountedKey(const Unit * unit, int slot)
{
    if (std::cmp_greater_equal(slot, unit->unitType->count))
    {
        return 0;
    }

    const auto * weapon = unit->mounted.at(slot);
    return weapon != nullptr ? weapon->key : -1;
}

void writeUnit(Writer * writer, const Unit * unit)
{
    put16(writer, unit->position.x);
    put16(writer, unit->position.y);
    put32(writer, unit->flags);
    put16(writer, unit->movement);
    put16(writer, unit->uses);
    put16(writer, unit->snapFireShots);
    put16(writer, unit->position.facing);
    put16(writer, unit->formation_x);
    put16(writer, unit->formation_y);
    put16(writer, unit->route.goal.x);
    put16(writer, unit->route.goal.y);
    put32(writer, unit->route.count);

    for (int i = 0; i < slot_rules::routeRuns; i++)
    {
        put8(writer, unit->route.runs.at(i).length);
        put8(writer, unit->route.runs.at(i).direction);
    }

    put32(writer, (unit->replacement != nullptr) ? unit->replacement->key : 0);
    put16(writer, unitFrame(unit));
    put32(writer, std::to_underlying(unit->id));
    /* During battle the saved position fraction counts prior Close Combat engagements until
       the unit's next refresh. */
    put16(writer, unit->engagements);

    if ((unit->flags & unit_flag::aircraft) != 0U)
    {
        put32(writer, unit->altitude);
    }

    if ((unit->flags & unit_flag::shielded) != 0U)
    {
        put8(writer, unit->capacity);
        put8(writer, unit->shields_down);
        put8(writer, unit->damage);
        put8(writer, unit->equipment_reserved);
        put16(writer, unit->disabled_slots);
        put16(writer, unit->marked_slots);

        if ((unit->flags & unit_flag::titan) != 0U)
        {
            for (int i = 0; i < slot_rules::mountSlots; i++)
            {
                put32(writer, unit->quantity.at(i));
            }

            for (int i = 0; i < slot_rules::mountSlots; i++)
            {
                put32(writer, mountedKey(unit, i));
            }

            for (int i = 0; i < slot_rules::pageSlots; i++)
            {
                put32(writer, unit->pages.at(i));
            }
        }

        return;
    }

    if ((unit->flags & unit_flag::squad) == 0U)
    {
        return;
    }

    /* The save format repeats X jitter in place of Y. */
    for (int copy = 0; copy < 2; copy++)
    {
        for (int i = 0; i < board::squadMembers; i++)
        {
            put8(writer, unit->scatter.at(i).front());
        }
    }

    for (int i = 0; i < board::squadMembers; i++)
    {
        put16(writer, unit->squad_x.at(i));
    }

    for (int i = 0; i < board::squadMembers; i++)
    {
        put16(writer, unit->squad_y.at(i));
    }

    int live = 1;
    unsigned mask = 0;

    for (int i = 0; i < 4; i++)
    {
        if (unit->rolls.at(i) == 0U)
        {
            continue;
        }

        live++;
        mask |= weapon_bank::mask(i);
    }

    put16(writer, live);
    put16(writer, unit->second_half);
    put16(writer, unit->squad_pose);
    put16(writer, unit->squad_flags);
    put32(writer, unit->transportId ? std::to_underlying(*unit->transportId) + 1 : 0);
    put16(writer, unit->transportMovementBudget);
    put16(writer, mask);
}

/* Save up to four distinct unit types in first-occurrence order. The reader consumes one
   contiguous run per type. */
struct DetachmentComposition
{
    std::array<const UnitType *, 4> unitTypes;
    std::array<unsigned, 4> capacity;
    std::array<unsigned, 4> live;
};

bool collectUnitTypes(DetachmentComposition * types, const DetachmentCard * card)
{
    for (int i = 0; i < card->count; i++)
    {
        const UnitType * unitType = card->unitTypes.at(i);
        int j = 0;

        while ((j < 4) && (types->unitTypes.at(j) != nullptr) && (types->unitTypes.at(j) != unitType))
        {
            j++;
        }

        if ((j == 4) || (unitType == nullptr))
        {
            return false;
        }

        types->unitTypes.at(j) = unitType;
        types->capacity.at(j)++;
    }

    return true;
}

void writeBattleDetachment(Writer * writer, const Session * session, int side, int detachment, const DetachmentCard * card)
{
    const int slot = (side != 0) ? session->enemyDetachmentSlot.at(detachment) : session->localDetachmentSlot.at(detachment);
    DetachmentComposition types = {};

    if (!collectUnitTypes(&types, card))
    {
        writer->failed = true;
        return;
    }

    int count = 0;
    int type = 0;

    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);

        if ((unit->side != side) || (unit->detachment != detachment) || unit->detached)
        {
            continue;
        }

        while ((type < 4) && (types.unitTypes.at(type) != unit->unitType))
        {
            type++;
        }

        if ((type == 4) || (++types.live.at(type) > types.capacity.at(type)))
        {
            writer->failed = true;
            return;
        }

        count++;
    }

    count += session->vacancies.at(side).at(detachment);

    if ((count > card->count) ||
        ((count == 0) != ((session->detachmentFlags.at(side).at(detachment) & slot_rules::emptyDetachment) != 0U)))
    {
        writer->failed = true;
        return;
    }

    put16(writer, board::heading(session->anchors.at(side).at(detachment).facing));
    put16(writer, count);
    put16(writer, 1);
    put16(writer, slot_rules::formationWidth);
    put32(writer, session->detachmentFlags.at(side).at(detachment));
    put16(writer, side);
    put16(writer, slot);
    put16(writer, 0);
    put16(writer, session->baseline.at(side).at(detachment));
    put16(writer, detachmentExperience(session, side, detachment));
    put16(writer, session->losses.at(side).at(detachment));
    put16(writer, card->key);

    for (int i = 0; i < 4; i++)
    {
        put16(writer, (types.unitTypes.at(i) != nullptr) ? types.unitTypes.at(i)->key : 0);
    }

    for (int i = 0; i < 4; i++)
    {
        put16(writer, types.live.at(i));
    }

    for (int i = 0; i < session->count; i++)
    {
        const Unit * f = &session->units.at(i);

        if ((f->side != side) || (f->detachment != detachment) || f->detached)
        {
            continue;
        }

        writeUnit(writer, f);
    }
}

void writePlayerHeader(const Session * session, int side, Writer * writer, bool quick)
{
    const Position position = playerEdge(session, side);
    const int singleBudget = side != 0 ? session->enemy_budget : session->budget;
    const int budget = session->hotseat ? session->roster.at(side).budget : singleBudget;
    const std::array<int, 12> fields = {
        {
            session->companies.at(side),
            0,
            side,
            position.x,
            position.y,
            (side != session->owner) && !session->hotseat ? 2 : 0,
            0,
            session->faction.at(side),
            side,
            quick ? budget : 1000,
            quick ? session->scenario : 800,
            (side != 0) ? session->enemy_points : session->points,
        },
    };

    for (int i = 0; i < slot_rules::playerFields; i++)
    {
        put32(writer, fields.at(i));
    }
}

void writeCompanyDetachments(const Session * session,
                             int side,
                             Writer * writer,
                             const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                             int i)
{
    int detachmentCount = 0;
    int heading = 0;

    for (int j = 0; j < board::detachmentSlots; j++)
    {
        if ((cards.at(j) == nullptr) || std::cmp_not_equal(session->detachmentCompany.at(side).at(j), i))
        {
            continue;
        }

        detachmentCount++;
        heading = session->anchors.at(side).at(j).facing;
    }

    put32(writer, detachmentCount);
    put32(writer, i);
    append(writer, nullptr, slot_rules::rosterPadding);
    put32(writer, heading);
    append(writer, nullptr, slot_rules::companyPadding);

    for (int j = 0; j < board::detachmentSlots; j++)
    {
        if ((cards.at(j) != nullptr) && std::cmp_equal(session->detachmentCompany.at(side).at(j), i))
        {
            writeBattleDetachment(writer, session, side, j, cards.at(j));
        }
    }
}

void writePlayer(Writer * writer, const Session * session, int side)
{
    const bool quick = (session->flags & match_flag::quickBattle) != 0;
    const bool editable =
        (quick && ((side == 0) || session->hotseat)) || ((session->force_count != 0) && (side == session->owner));
    const auto & cards = ((side != 0) ? session->opponent : session->local);
    writePlayerHeader(session, side, writer, quick);

    append(writer, session->commander.at(side).data(), game_limits::commanderBytes);

    for (int i = 0; i < 4; i++)
    {
        if (editable && !session->restored)
        {
            if ((session->roster.at(side).mask & binary::bit(i)) == 0U)
            {
                continue;
            }
        }
        else if (i >= session->companies.at(side))
        {
            break;
        }

        writeCompanyDetachments(session, side, writer, cards, i);
    }
}

void writeBattle(Writer * writer, const Session * session)
{
    const std::array<int, 11> fields = {
        {
            session->owner,
            session->battle->pending,
            session->action_mode,
            0,
            static_cast<int>(weapon_bank::mask(session->battle->bank)),
            session->round,
            session->turn,
            static_cast<int>(session->battle->fields),
            session->enemy_region,
            session->review,
            session->zoom,
        },
    };

    for (int i = 0; i < slot_rules::battleFields; i++)
    {
        put32(writer, fields.at(i));
    }

    writeStructures(writer, &session->map);
    const Region * region = battleRegion(session);
    put32(writer, region->objective_count);

    for (int i = static_cast<int>(region->objective_count) - 1; i >= 0; i--)
    {
        put32(writer, 0);
        put32(writer, region->objectives.at(i).front());
        put32(writer, region->objectives.at(i).at(1));
        put32(writer, session->objective_owner.at(i));
    }

    put32(writer, 2);
    writePlayer(writer, session, 0);
    writePlayer(writer, session, 1);
    put32(writer, session->battle->no_selection ? 0 : std::to_underlying(session->units.at(session->selected).id) + 1);
    put32(writer, 0); // No secondary actor while orders are idle.
    put32(writer, static_cast<uint32_t>(session->battle->strikeUsed));
    const int prior = session->battle->priorSelection;
    put32(writer, prior < 0 ? 0 : std::to_underlying(session->units.at(prior).id) + 1);
    if (session->battle->pulse_count == 0)
    {
        put32(writer, 0);
    }
    else
    {
        const auto fieldsData = combat_effects::saveFields(*session->battle);

        if (fieldsData.bytes == nullptr)
        {
            writer->failed = true;
            return;
        }

        append(writer, fieldsData.bytes, fieldsData.size);
    }

    put32(writer, session->battle->recorded_count);

    for (int i = 0; i < session->battle->recorded_count; i++)
    {
        const Fallen * item = &session->battle->fallen.at(session->battle->loss_order.at(i));
        put16(writer, item->cell.x);
        put16(writer, item->cell.y);
        put16(writer, item->x);
        put16(writer, item->y);
        put32(writer, item->key);
        put16(writer, item->frame);
    }
}

} // namespace

Asset combat_effects::saveFields(const Battle & battle)
{
    constexpr size_t largestRecord = 230; // Pulsa adds radius and direction to the Vortex layout.
    Writer output(sizeof(uint32_t) + (largestRecord * static_cast<size_t>(battle.pulse_count)));
    auto * writer = &output;
    put32(writer, battle.pulse_count);

    for (const auto & field : std::span{battle.pulses}.first(battle.pulse_count))
    {
        const auto * p = &field;

        if (p->phase < PulsePhase::Settling)
        {
            writer->failed = true;
        }

        put32(writer, p->vortex ? slot_rules::vortexPage : slot_rules::pulsePage);
        put32(writer, p->owner);

        for (int j = 0; std::cmp_less(j, game_limits::pulseCells); j++)
        {
            put32(writer, p->snapshot.terrain.at(j));
        }

        for (int j = 0; std::cmp_less(j, game_limits::pulseCells); j++)
        {
            put32(writer, p->snapshot.height.at(j));
        }

        put32(writer, static_cast<uint32_t>(p->marked));
        put16(writer, p->center.x);
        put16(writer, p->center.y);
        put32(writer, p->state);

        if (!p->vortex)
        {
            put32(writer, p->radius);
            put32(writer, p->direction);
        }

        put16(writer, p->weapon->key);
    }

    if (output.failed)
    {
        return {};
    }

    output.storage.size = output.contents().size;
    return std::move(output.storage);
}

namespace
{

bool readTitanEquipment(Unit * unit, Game * game, Reader * reader, const UnitType * unitType)
{
    for (int i = 0; i < slot_rules::mountSlots; i++)
    {
        if (dword(reader) != static_cast<unsigned>(unit->quantity.at(i)))
        {
            return false;
        }
    }

    for (int i = 0; i < slot_rules::mountSlots; i++)
    {
        const int key = binary::signedDword(reader);

        if (std::cmp_less(i, unitType->count) && ((unitType->flags & unit_type_flag::configurable) != 0U) &&
            (unitType->weapons.at(i) == -1))
        {
            if (!mountWeapon(&game->catalog, unit, i, key))
            {
                return false;
            }
        }
        else if (key != mountedKey(unit, i))
        {
            return false;
        }
    }

    for (int i = 0; i < slot_rules::pageSlots; i++)
    {
        const unsigned page = dword(reader);

        if (page > INT16_MAX)
        {
            return false;
        }

        unit->pages.at(i) = static_cast<int16_t>(page);
    }

    /* The first active descriptor naming a marked mount supplies its damaged channel. Entry
       zero describes the smoke anchor. */
    for (int i = 0; std::cmp_less(i, unitType->count); i++)
    {
        if ((unit->marked_slots & binary::bit(i)) == 0U)
        {
            continue;
        }

        for (int j = 1; j < slot_rules::layerCount; j++)
        {
            const uint32_t layer = unitType->damage.at(j);

            if (((layer & slot_rules::layerMask) == 0U) || (static_cast<int8_t>(layer >> binary::wordBits) != i))
            {
                continue;
            }

            unit->damaged_channels |= 1U << ((layer >> binary::highByteShift) & slot_rules::channelMask);
            break;
        }
    }

    return !reader->failed && validMounts(unit);
}

/* Build the unit first (including the capacity roll), then overlay the persisted state.
   Validate SET page IDs when loading art. */
bool readEquipment(Game * game, Reader * reader, Unit * unit)
{
    const UnitType * unitType = unit->unitType;
    equipUnit(unit, &game->rng);
    const int base = binary::signExtend(unitType->capacity);
    unit->capacity = byte(reader);
    unit->shields_down = byte(reader);
    unit->damage = byte(reader);
    unit->equipment_reserved = byte(reader);
    unit->disabled_slots = word(reader);
    unit->marked_slots = word(reader);

    if ((base >= 0 ? base != unit->capacity : (unit->capacity <= -base) || (unit->capacity > slot_rules::mountSlots - base)) ||
        (unit->shields_down > unit->capacity) || std::cmp_greater_equal(unit->damage, unitType->limit) ||
        (((unit->marked_slots | unit->disabled_slots) & ~(slot_rules::driveMask | (binary::bit(unitType->count) - 1))) != 0U))
    {
        return false;
    }

    if ((unit->flags & unit_flag::titan) == 0U)
    {
        return !reader->failed;
    }

    /* Uses and Snap Fire shots are four independent nibbles, not scalar totals.
       An empty bank cannot retain a shot. Bank three never reacts. */
    const std::array<int, 4> banks = {{0, unitType->split, unitType->mount.front(), unitType->mount.at(1)}};

    for (int i = 0; i < 4; i++)
    {
        const int uses = weapon_bank::value(unit->uses, i);
        const int snapFireShots = weapon_bank::value(unit->snapFireShots, i);

        if (((i != 0) && (banks.at(i) == 0) && ((uses != 0) || (snapFireShots != 0))) || (uses > (i == 2 ? 1 : 2)) ||
            (snapFireShots > (i == 2 ? 0 : 1)))
        {
            return false;
        }
    }

    return readTitanEquipment(unit, game, reader, unitType);
}

/* A handover can interrupt the turn into the last leg. The vehicle comes to rest on
   reload, but the run survives until a new order replaces it. Validate the remaining leg
   even though there is no movement callback to resume. */
bool retainedLeg(const Session * session, const Unit * unit)
{
    const Route * route = &unit->route;

    if ((session->force_count == 0) || (session->stage == 0U) || (route->count != 1) ||
        ((unit->flags & slot_rules::invalidRouteFlags) != 0U))
    {
        return false;
    }

    const Run run = route->runs.front();

    if ((run.length == 0U) || (run.direction > slot_rules::lastHeading))
    {
        return false;
    }

    int x = unit->position.x;
    int y = unit->position.y;

    for (int i = 0; std::cmp_less(i, run.length); i++)
    {
        y += step_y.at(binary::parity(x)).at(run.direction);
        x += step_x.at(run.direction);

        if (mapCell(&session->map, x, y) == nullptr)
        {
            return false;
        }
    }

    return (x == route->goal.x) && (y == route->goal.y);
}

/* Unused run bytes remain opaque even after arrival. */
unsigned unitExtension(int size, int kind)
{
    constexpr unsigned vehicle = 0x400U;
    constexpr unsigned shieldedVehicle = 0xc00U;

    if (size > 1)
    {
        return unit_flag::squad;
    }

    switch (kind)
    {
        case slot_rules::titan:
            return shieldedVehicle;

        case 4:
        case slot_rules::heavyVehicle:
            return vehicle;

        case slot_rules::aircraft:
            return unit_flag::aircraft;

        default:
            return 0;
    }
}

bool readReplacement(Game * game, const UnitType * unitType, Unit * unit, unsigned replacement)
{
    if (unitType->key == slot_rules::variableMount)
    {
        if ((replacement > INT16_MAX) || !mountWeapon(&game->catalog, unit, 1, static_cast<int>(replacement)))
        {
            return false;
        }
    }
    else if (replacement != 0U)
    {
        return false;
    }

    return true;
}

bool checkSpentLauncher(const UnitType * unitType, const Unit * unit, int kind)
{
    if (((unit->flags & unit_flag::embarked) == 0U) || (kind == 1))
    {
        return true;
    }

    return (kind == slot_rules::launcherKind) &&
           ((unitType->key == slot_rules::launcherUnit) || (unitType->key == slot_rules::variableMount)) &&
           (unit->snapFireShots == 0) && (binary::masked(unit->uses, ~slot_rules::thirdShot) == 0) &&
           (((unit->flags & unit_flag::cargo) == 0U) || ((unit->uses == 0) && (unit->movement == 0)));
}

bool readSquadPose(Reader * reader, Unit * unit, int size)
{
    if ((size == 2) && (unit->digging || unit->covered))
    {
        return false;
    }

    const auto x = reader->read(game_limits::squadMembers);
    const auto duplicate = reader->read(game_limits::squadMembers);

    if (!x || !duplicate || !std::ranges::equal(*x, *duplicate))
    {
        return false;
    }

    for (int i = 0; i < board::squadMembers; i++)
    {
        unit->scatter.at(i).front() = static_cast<int8_t>(storage::at(*duplicate, i));
    }

    for (int i = 0; i < board::squadMembers; i++)
    {
        unit->squad_x.at(i) = binary::signedWord(reader);
    }

    for (int i = 0; i < board::squadMembers; i++)
    {
        unit->squad_y.at(i) = binary::signedWord(reader);
    }

    int live = word(reader);
    unit->second_half = binary::signedWord(reader);
    unit->squad_pose = binary::signedWord(reader);
    unit->squad_flags = binary::signedWord(reader);

    if (auto const link = dword(reader))
    {
        unit->transportId = UnitId{link - 1};
    }

    if (!!unit->transportId != ((unit->flags & unit_flag::embarked) != 0U))
    {
        return false;
    }

    unit->transportMovementBudget = binary::signedWord(reader);
    const unsigned mask = word(reader);

    for (int i = 0; i < 4; i++)
    {
        const unsigned nibble = (mask >> weapon_bank::shift(i)) & weapon_bank::nibble;

        if (nibble == 0U)
        {
            unit->rolls.at(i) = 0;
        }
        else if ((nibble == weapon_bank::nibble) && (i < size - 1))
        {
            live--;
        }
        else
        {
            return false;
        }
    }

    return live == 1;
}

bool readAircraftPose(const Session * session, Unit * unit, int frame, bool parked, unsigned altitude)
{
    if (parked)
    {
        const unsigned height = unit->flight_floor + 32;

        if (unit->position.y != -2)
        {
            return false;
        }

        const bool quick = (session->flags & match_flag::quickBattle) != 0;
        const int returning = board::standing(quick && (unit->side == 0) ? board::west : 2);

        if ((frame == returning) && (quick || (session->round >= 2)) && (altitude == board::cruiseAltitude))
        {
            unit->recall_frame = frame;
        }
        else if (altitude != (height < board::cruiseAltitude ? board::cruiseAltitude : height))
        {
            return false;
        }
    }
    else if ((session->flags & match_flag::quickBattle) != 0)
    {
        return ((unit->unitType->flags & unit_type_flag::strikeCraft) != 0U) && ((unit->flags & slot_rules::parked) != 0U) &&
               (altitude > 0U) && (altitude <= board::cruiseAltitude) && ((altitude % board::elevationStep) == 0U);
    }
    else if (((session->flags & match_flag::opening) == 0) || (altitude == 0U) || (altitude >= board::cruiseAltitude) ||
             ((altitude % board::elevationStep) != 0U))
    {
        return false;
    }

    return true;
}

bool checkUnitPose(const UnitType * unitType,
                   int side,
                   const Reader * reader,
                   Session * session,
                   const Unit * unit,
                   int frame,
                   int kind,
                   bool turning)
{
    const int stance = unitFrame(unit);
    const bool recoil =
        (kind == 7) ||
        ((kind != 1) && ((session->force_count != 0) || (((session->flags & match_flag::opening) != 0) && (side == 0))));
    constexpr unsigned contactPose = 0x100U;
    constexpr unsigned primaryRecoil = 0x20U;
    constexpr unsigned secondaryRecoil = 0x40U;
    const auto pose = [stance](unsigned bank) { return static_cast<int>(bank | static_cast<unsigned>(stance)); };
    const bool contact = (session->force_count != 0) && ((kind == 2) || (kind == 5)) && (frame == pose(contactPose));

    if ((frame != stance) && !turning && !contact && (!unit->transportId || (frame != 0)) &&
        (!recoil || ((frame != pose(primaryRecoil)) && ((unitType->split == 0) || (frame != pose(secondaryRecoil))))))
    {
        return false;
    }

    session->count++;
    return !reader->failed;
}

bool validateUnitLocation(const Session * session,
                          const Reader * reader,
                          const Unit * unit,
                          int side,
                          int detachment,
                          int unitSlot,
                          bool parked)
{
    const UnitType * unitType = unit->unitType;
    const auto & strip = battleRegion(session)->enemy.strips.at(detachment);
    const bool unused = (side != session->owner) && (session->force_count != 0) && (session->round == 1) && (unitSlot > 0) &&
                        (strip.at(unitSlot).x == 0) && (strip.at(unitSlot).y == -2) && (strip.at(unitSlot).facing == 0);

    if ((unit->position.y < 0) && (!(parked || unused) || (unit->position.x != 0) || (unit->position.y != -2) ||
                                   (unit->route.goal.x != 0) || (unit->route.goal.y != -2)))
    {
        return false;
    }

    if ((unit->engagements > board::detachmentSlots * board::unitsPerCard) || reader->failed ||
        (unit->id == UnitId{UINT32_MAX}) || (mapCell(&session->map, unit->route.goal.x, unit->route.goal.y) == nullptr) ||
        (mapCell(&session->map, unit->position.x, unit->position.y) == nullptr) ||
        ((unit->flags & slot_rules::parkedMask) != (parked ? unit_flag::destroyed : 0U)) ||
        (unit->movement >
         (unitType->speed * 2) + (((unitType->flags & slot_rules::variableSpeed) != 0U) ? board::dieSides : 0)))
    {
        return false;
    }

    for (int i = 0; i < session->count; i++)
    {
        if (unit->id == session->units.at(i).id)
        {
            return false;
        }
    }

    return true;
}

bool readPoseExtension(Game * game,
                       Reader * reader,
                       Unit * unit,
                       int frame,
                       int kind,
                       int size,
                       unsigned extension,
                       bool parked)
{
    const Session * session = &game->session;
    const UnitType * unitType = unit->unitType;

    /* Hidden expendable launchers stay in their detachment. Refresh their third bank and
       movement next turn even though they cannot act. */
    if (!checkSpentLauncher(unitType, unit, kind))
    {
        return false;
    }

    if (size > 1)
    {
        makeSquad(unit, &game->rng);
        unit->digging = frame == board::digPose;
        unit->covered = binary::masked(frame, slot_rules::coveredPose) != 0;

        if (!readSquadPose(reader, unit, size))
        {
            return false;
        }
    }
    else if (kind == slot_rules::aircraft)
    {
        const unsigned altitude = dword(reader);
        unit->flight_floor =
            binary::masked(mapCell(&session->map, unit->position.x, unit->position.y)->feature, board::heightMask);

        if (!readAircraftPose(session, unit, frame, parked, altitude))
        {
            return false;
        }

        unit->altitude = static_cast<int>(altitude);
    }
    else if (extension != 0U)
    {
        if (!readEquipment(game, reader, unit))
        {
            return false;
        }
    }
    else if ((kind != 2) && (kind != slot_rules::launcherKind))
    {
        return false;
    }

    return true;
}

bool readUnit(Game * game, Reader * reader, const UnitType * unitType, int side, int detachment, int unitSlot)
{
    Session * session = &game->session;

    if (static_cast<size_t>(session->count) >= sizeof session->units / sizeof *session->units.data())
    {
        return false;
    }

    Unit * unit = &session->units.at(session->count);
    unit->unitType = unitType;
    unit->target = -1;
    unit->side = side;
    unit->detachment = detachment;
    unit->position.x = static_cast<int16_t>(word(reader));
    unit->position.y = static_cast<int16_t>(word(reader));
    unit->flags = dword(reader);
    unit->movement = word(reader);
    unit->uses = word(reader);
    unit->snapFireShots = word(reader);
    unit->position.facing = word(reader);
    unit->formation_x = binary::signedWord(reader);
    unit->formation_y = binary::signedWord(reader);
    unit->route.goal.x = static_cast<int16_t>(word(reader));
    unit->route.goal.y = static_cast<int16_t>(word(reader));
    const unsigned runs = dword(reader);

    if (runs > 1)
    {
        return false;
    }

    unit->route.count = static_cast<int>(runs);

    for (int i = 0; i < slot_rules::routeRuns; i++)
    {
        unit->route.runs.at(i).length = byte(reader);
        unit->route.runs.at(i).direction = byte(reader);
    }

    const unsigned replacement = dword(reader);

    if (!readReplacement(game, unitType, unit, replacement))
    {
        return false;
    }

    const int frame = word(reader);
    unit->id = UnitId{dword(reader)};
    unit->engagements = word(reader);
    const int kind = unit_type_flag::kind(unitType->flags);
    const bool strike =
        (kind == slot_rules::aircraft) && ((unitType->flags & unit_type_flag::strikeCraft) != 0U) &&
        (((session->flags & match_flag::quickBattle) != 0) || ((side != session->owner) && (session->force_count != 0)));
    const bool parked = strike && ((unit->flags & 0x600000U) == 0x600000);

    if (!validateUnitLocation(session, reader, unit, side, detachment, unitSlot, parked))
    {
        return false;
    }

    /* A vehicle can exhaust its budget while turning or finish a run
       on its exact destination. The moving mode survives the handover
       even though the run list is empty and the pose is idle. */
    const int mode = board::withHeading(unit->position.facing, 0);
    const int size = squadSize(unitType);
    const bool arrived = (session->force_count != 0) && (unit->route.goal.x == unit->position.x) &&
                         (unit->route.goal.y == unit->position.y) && (frame == board::heading(unit->position.facing));
    const bool turning = (runs != 0U) && (mode == 0x30);

    if ((runs != 0U) && !retainedLeg(session, unit))
    {
        return false;
    }

    if (turning &&
        ((frame >= board::directions) || (unit->route.runs.front().direction != board::heading(unit->position.facing))))
    {
        return false;
    }

    if ((mode != slot_rules::standingMode) &&
        ((mode != board::advancing) || (size != 1) || (((unit->flags & slot_rules::acted) == 0U) && !arrived && !turning)))
    {
        return false;
    }

    const unsigned extension = unitExtension(size, kind);

    if ((unit->flags & slot_rules::extensionMask) != extension)
    {
        return false;
    }

    if (!readPoseExtension(game, reader, unit, frame, kind, size, extension, parked))
    {
        return false;
    }

    /* Weapon and close-combat poses can outlast the combat callback.
       The reload places the vehicle in its stationary pose. */
    return checkUnitPose(unitType, side, reader, session, unit, frame, kind, turning);
}

bool checkRosterSlot(int side,
                     int detachment,
                     Session * session,
                     int slot,
                     const DetachmentCard * card,
                     std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards)
{
    return (card == cards.at(detachment)) &&
           (((side != 0) ? session->enemyDetachmentSlot.at(detachment) : session->localDetachmentSlot.at(detachment)) == slot);
}

void tallyUnitType(DetachmentComposition & types, const UnitType * unitType)
{
    for (int k = 0; k < 4; k++)
    {
        if (types.unitTypes.at(k) == unitType)
        {
            types.capacity.at(k)--;
        }
    }
}

bool checkOrders(const Session & session, bool shared, int count, int side, unsigned flags, bool actionable)
{
    const bool spent = (flags & slot_rules::spent) != 0U;

    if (count == 0)
    {
        return spent;
    }

    // In shared rounds a finished detachment can have unused allowances,
    // and either side can have detachments waiting for another activation.
    if (shared)
    {
        return true;
    }

    if ((side != session.turn) && ((session.round > 1) || (session.turn != 0)))
    {
        return spent;
    }

    return !spent || !actionable;
}

bool checkDetachmentTotals(Game * game,
                           Reader * reader,
                           int side,
                           int detachment,
                           Session * session,
                           int count,
                           uint32_t flags,
                           DetachmentComposition & types)
{
    for (int i = 0; i < 4; i++)
    {
        if (word(reader) != ((types.unitTypes.at(i) != nullptr) ? types.unitTypes.at(i)->key : 0))
        {
            return false;
        }
    }

    int total = 0;

    for (int i = 0; i < 4; i++)
    {
        types.live.at(i) = word(reader);

        if (types.live.at(i) > types.capacity.at(i))
        {
            return false;
        }

        total += static_cast<int>(types.live.at(i));
    }

    if (reader->failed || (total + session->vacancies.at(side).at(detachment) != count))
    {
        return false;
    }

    bool actionable = false;
    int unitSlot = 0;

    for (int i = 0; i < 4; i++)
    {
        for (unsigned j = 0; j < types.live.at(i); j++)
        {
            if (!readUnit(game, reader, types.unitTypes.at(i), side, detachment, unitSlot++))
            {
                return false;
            }

            const Unit * unit = &session->units.at(session->count - 1);

            if ((unit->uses != 0) || (unit->movement != 0))
            {
                actionable = true;
            }
        }
    }

    return checkOrders(*session, game->shared_turn != 0, count, side, flags, actionable);
}

bool assignDetachmentSlot(Session * session,
                          int side,
                          int detachment,
                          int rosterIndex,
                          int slot,
                          const DetachmentCard * card,
                          bool computer)
{
    auto & cards = (side != 0) ? session->opponent : session->local;

    if (!computer)
    {
        if (!checkRosterSlot(side, detachment, session, slot, card, cards))
        {
            return false;
        }
    }
    else if ((session->flags & match_flag::quickBattle) == 0)
    {
        const Regiment * enemy = &battleRegion(session)->enemy;

        if ((rosterIndex >= enemy->detachmentCount) || std::cmp_not_equal(slot, enemy->slots.at(rosterIndex)) ||
            (enemy->keys.at(rosterIndex) != card->key) ||
            (enemy->company.at(rosterIndex) != session->detachmentCompany.at(side).at(detachment)))
        {
            return false;
        }
    }

    if ((side != 0) && ((session->flags & match_flag::quickBattle) != 0) && (detachment != 0) &&
        (session->detachmentCompany.at(side).at(detachment - 1) == session->detachmentCompany.at(side).at(detachment)) &&
        std::cmp_less_equal(slot, session->enemyDetachmentSlot.at(detachment - 1)))
    {
        return false;
    }

    if (side != 0)
    {
        session->enemyDetachmentSlot.at(detachment) = slot;
    }
    else
    {
        session->localDetachmentSlot.at(detachment) = slot;
    }

    cards.at(detachment) = card;

    return true;
}

bool checkDeploymentPoints(Session * session,
                           int side,
                           int detachment,
                           const DetachmentCard * card,
                           bool computer,
                           DetachmentComposition & types,
                           int baseline)
{
    /* Empty roster slots count toward detachment size, but only deployed units contribute to
       its suppression baseline. */
    int points = card->price;

    if (!computer && (session->force_count != 0))
    {
        points = 0;

        for (int j = 0; j < card->count; j++)
        {
            const UnitType * unitType = card->unitTypes.at(j);

            if ((session->roster.at(side).live.at(detachment) & reg::unitBit(j)) != 0U)
            {
                points += unitType->price;
            }
            else
            {
                tallyUnitType(types, unitType);
            }
        }

        session->vacancies.at(side).at(detachment) = card->count - session->roster.at(side).strength.at(detachment);
    }

    if (baseline != points)
    {
        return false;
    }

    return true;
}

int missingUnitPoints(const DetachmentComposition & types)
{
    int points = 0;

    for (size_t i = 0; i < types.unitTypes.size(); i++)
    {
        if (types.unitTypes.at(i) != nullptr)
        {
            const int missing = static_cast<int>(types.capacity.at(i) - types.live.at(i));
            points += missing * types.unitTypes.at(i)->price;
        }
    }

    return points;
}

bool readBattleDetachment(Game * game, Reader * reader, int side, int detachment, int rosterIndex, int & lostPoints)
{
    Session * session = &game->session;
    const int facing = word(reader);
    const int count = word(reader);

    if ((facing > slot_rules::lastHeading) || (word(reader) != 1) || (word(reader) != slot_rules::formationWidth))
    {
        return false;
    }

    const uint32_t flags = dword(reader);

    if (((flags & ~slot_rules::detachmentState) != ((count == 0) ? slot_rules::emptyDetachment : 0U)) ||
        std::cmp_not_equal(word(reader), side))
    {
        return false;
    }

    session->detachmentFlags.at(side).at(detachment) = flags;
    const int slot = word(reader);

    if ((slot < 1) || (slot > 4) || (word(reader) != 0U))
    {
        return false;
    }

    const int baseline = word(reader);

    if (word(reader) != detachmentExperience(session, side, detachment))
    {
        return false;
    }

    session->losses.at(side).at(detachment) = binary::signedWord(reader);

    if (session->losses.at(side).at(detachment) < 0)
    {
        return false;
    }

    const DetachmentCard * card = findDetachmentCard(&game->catalog, word(reader));
    const bool computer = (side != session->owner) && !session->hotseat;

    if ((card == nullptr) || (card->count == 0) || (count > card->count) || (baseline == 0))
    {
        return false;
    }

    if (!assignDetachmentSlot(session, side, detachment, rosterIndex, slot, card, computer))
    {
        return false;
    }

    const bool strike = ((computer && (session->force_count != 0)) || ((session->flags & match_flag::quickBattle) != 0)) &&
                        ((card->unitTypes.front()->flags & 0x40f0U) == 0x4090);

    if (((flags & slot_rules::parkedDetachment) != 0U) != strike)
    {
        return false;
    }

    DetachmentComposition types = {};

    if (!collectUnitTypes(&types, card))
    {
        return false;
    }

    if (!checkDeploymentPoints(session, side, detachment, card, computer, types, baseline))
    {
        return false;
    }

    session->baseline.at(side).at(detachment) = static_cast<int16_t>(baseline);
    // Only the facing is serialized. Unit positions are restored separately.
    session->anchors.at(side).at(detachment).facing = facing;

    if (!checkDetachmentTotals(game, reader, side, detachment, session, count, flags, types))
    {
        return false;
    }

    // In Quick Battle every purchased unit deploys. A first-turn manual
    // save can already have casualties, including ones without wrecks.
    if ((session->flags & match_flag::quickBattle) != 0)
    {
        lostPoints += missingUnitPoints(types);
    }

    return true;
}

bool readPlayerHeader(int side, Reader * reader, Session * s, bool quick, bool computer)
{
    s->faction.at(side) = side == (s->hotseat ? 1 : s->owner) ? s->side : slot_rules::factionSum - s->side;
    const Position position = playerEdge(s, side);
    const std::array<int, 8> fields = {{0, side, position.x, position.y, computer ? 2 : 0, 0, s->faction.at(side), side}};

    for (int i = 0; i < slot_rules::headerFields; i++)
    {
        if (dword(reader) != static_cast<unsigned>(fields.at(i)))
        {
            return false;
        }
    }

    const int budget = binary::signedDword(reader);

    if (s->hotseat)
    {
        if ((static_cast<unsigned>(budget) > slot_rules::maxBudget) || ((side != 0) && (budget != s->budget)))
        {
            return false;
        }

        s->roster.at(side).budget = budget;
    }
    else if (quick && (side != 0))
    {
        if ((budget < slot_rules::minBudget) || (budget > slot_rules::computerBudget))
        {
            return false;
        }

        s->enemy_budget = budget;
    }
    else if (budget != (quick ? s->budget : slot_rules::defaultPoints))
    {
        return false;
    }

    if (dword(reader) != static_cast<unsigned>(quick ? s->scenario : slot_rules::defaultMap))
    {
        return false;
    }

    return true;
}

void readEnemyStrength(int side, Session * s, int & strength)
{
    if (side != 0)
    {
        for (int j = 0; j < board::detachmentSlots; j++)
        {
            strength += s->baseline.front().at(j);
        }
    }
}

bool checkCompanyHeader(Reader * reader, unsigned detachmentCount, unsigned heading)
{
    return (heading <= slot_rules::lastHeading) && ((detachmentCount != 0U) || (heading == 0U)) && (dword(reader) == 0U) &&
           (dword(reader) == 0U) && (dword(reader) == 0U) && (word(reader) == 0U);
}

struct DeploymentTotals
{
    std::array<int, map_limits::detachmentSlots> indices{};
    int deployed{};
    int detachment{};
    int points{};
    int lostPoints{};
};

bool readCompany(Game * game, Reader * reader, int side, bool computer, unsigned i, unsigned compact, DeploymentTotals & totals)
{
    Session * s = &game->session;
    const unsigned detachmentCount = dword(reader);
    const unsigned index = dword(reader);
    const unsigned openingDetachments = (s->flags & match_flag::opening) != 0 ? 4 : 3;
    const unsigned presetDetachments = i != 0U ? 0 : openingDetachments;

    if ((detachmentCount > 4) ||
        ((s->force_count == 0) && ((s->flags & slot_rules::customRoster) == 0) && (detachmentCount != presetDetachments)) ||
        ((index != i) && (index != compact)) || (dword(reader) != 0U) || (dword(reader) != 0U))
    {
        return false;
    }

    const unsigned heading = dword(reader);

    if (!checkCompanyHeader(reader, detachmentCount, heading))
    {
        return false;
    }

    for (unsigned j = 0; j < detachmentCount; j++, totals.detachment++)
    {
        if (!computer && (s->detachmentCompany.at(side).at(totals.detachment) != i))
        {
            return false;
        }

        s->detachmentCompany.at(side).at(totals.detachment) = compact;

        /* The saved facing belongs to the last detachment. Earlier detachments on a regional strip
           can face another direction. */
        if (((totals.deployed != 0) && (totals.detachment >= totals.deployed)) ||
            !readBattleDetachment(game,
                                  reader,
                                  side,
                                  totals.detachment,
                                  (totals.deployed != 0) ? totals.indices.at(totals.detachment) : totals.detachment,
                                  totals.lostPoints) ||
            ((j + 1 == detachmentCount) && std::cmp_not_equal(s->anchors.at(side).at(totals.detachment).facing, heading)))
        {
            return false;
        }

        totals.points += s->baseline.at(side).at(totals.detachment);
    }

    return true;
}

bool readCompanies(Game * game,
                   Reader * reader,
                   int side,
                   bool quick,
                   bool computer,
                   unsigned companies,
                   DeploymentTotals & totals)
{
    const Session * s = &game->session;
    unsigned compact = 0;

    for (unsigned i = 0; i < 4; i++)
    {
        if ((quick && ((side == 0) || s->hotseat)) || ((s->force_count != 0) && !computer))
        {
            if ((s->roster.at(side).mask & binary::bit(i)) == 0U)
            {
                continue;
            }
        }
        else if (i >= companies)
        {
            break;
        }

        if (!readCompany(game, reader, side, computer, i, compact, totals))
        {
            return false;
        }

        compact++;
    }

    return true;
}

bool validDeployment(const Session * s, int side, bool computer, const DeploymentTotals & totals, int points)
{
    if ((totals.detachment == 0) || ((totals.deployed != 0) && (totals.detachment != totals.deployed)) ||
        ((totals.detachment < board::detachmentSlots) && !computer &&
         (((side != 0) ? s->opponent.at(totals.detachment) : s->local.at(totals.detachment)) != nullptr)))
    {
        return false;
    }

    return (points >= 0) && (points <= totals.points) &&
           ((s->round != 1) || (s->turn != 0) || (points == std::max(0, totals.points - totals.lostPoints)));
}

bool readPlayer(Game * game, Reader * reader, int side)
{
    Session * s = &game->session;
    const bool quick = (s->flags & match_flag::quickBattle) != 0;
    const bool computer = (side != s->owner) && !s->hotseat;
    const unsigned companies = dword(reader);
    unsigned expected = quick || (s->force_count != 0) ? static_cast<unsigned>(s->companies.at(side)) : 1;

    if (computer)
    {
        expected = quick ? companies : battleRegion(s)->enemy.companies;
    }

    if ((companies == 0U) || (companies > 4) || (companies != expected))
    {
        return false;
    }

    s->companies.at(side) = static_cast<int>(companies);

    /* Quick setup leaves the last human's faction and unspent points
       in the global session. Each tactical player retains its own. */
    if (!readPlayerHeader(side, reader, s, quick, computer))
    {
        return false;
    }

    const int points = binary::signedDword(reader);
    const uint8_t * name = take(reader, game_limits::commanderBytes);

    if ((name == nullptr) || (memchr(name, 0, game_limits::commanderBytes) == nullptr))
    {
        return false;
    }

    memcpy(s->commander.at(side).data(), name, game_limits::commanderBytes);
    /* The battle list is compact. Recreate the original budget decisions
       from deployed points, not the surviving score in a later round. */
    DeploymentTotals totals;

    if (computer && (s->force_count != 0))
    {
        int strength = 0;

        /* During a counterattack the computer buys first, before
           the human's detachments contribute to the spending cap. */
        readEnemyStrength(side, s, strength);

        totals.deployed = deploymentCards(game, &battleRegion(s)->enemy, strength, totals.indices);

        if (totals.deployed == 0)
        {
            return false;
        }
    }

    if (!readCompanies(game, reader, side, quick, computer, companies, totals))
    {
        return false;
    }

    if (!validDeployment(s, side, computer, totals, points))
    {
        return false;
    }

    if (side != 0)
    {
        s->enemy_points = points;
    }
    else
    {
        s->points = points;
    }

    return !reader->failed;
}

struct Casualty
{
    const UnitType * unitType;
    int missing;
    int absent;
};

void countRosterLosses(Session * session,
                       std::array<Casualty, 2 * map_limits::detachmentSlots * 4> & ledger,
                       int & unitTypeCount,
                       int side)
{
    for (int j = 0; j < board::detachmentSlots; j++)
    {
        const DetachmentCard * card = (side != 0) ? session->opponent.at(j) : session->local.at(j);

        if (card == nullptr)
        {
            continue;
        }

        for (int i = 0; i < card->count; i++)
        {
            /* Empty positions at deployment cannot produce wrecks. */
            if ((side == session->owner) && (session->force_count != 0) &&
                ((session->roster.at(side).live.at(j) & reg::unitBit(i)) == 0U))
            {
                continue;
            }

            const UnitType * u = card->unitTypes.at(i);
            int k = 0;

            while ((k < unitTypeCount) && (ledger.at(k).unitType != u))
            {
                k++;
            }

            if (k == unitTypeCount)
            {
                ledger.at(unitTypeCount++).unitType = u;
            }

            ledger.at(k).absent++;
            ledger.at(k).missing += squadSize(u);
        }
    }
}

void subtractSurvivors(Session * session, std::array<Casualty, 2 * map_limits::detachmentSlots * 4> & ledger, int unitTypeCount)
{
    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);

        for (int k = 0; k < unitTypeCount; k++)
        {
            if (ledger.at(k).unitType != unit->unitType)
            {
                continue;
            }

            ledger.at(k).absent--;
            ledger.at(k).missing--;

            if ((unit->flags & unit_flag::squad) != 0U)
            {
                for (int j = 0; j < 4; j++)
                {
                    ledger.at(k).missing -= static_cast<int>(!(unit->rolls.at(j) == 0U));
                }
            }
        }
    }
}

/* The battle list follows the effects, in insertion order. Reconcile by unit key, since
   the two Ork infantry detachments use the same sheet. Each missing unit accounts for at
   most its original squad size. */
bool readFallen(Session * session, Reader * reader)
{
    constexpr size_t fallenBytes = 14;
    const unsigned count = dword(reader);

    if (reader->failed || (count > session->battle->fallen.size()) || (reader->left != fallenBytes * count))
    {
        return false;
    }

    std::array<Casualty, 2 * map_limits::detachmentSlots * 4> ledger = {};
    int unitTypeCount = 0;

    for (int side = 0; side < 2; side++)
    {
        countRosterLosses(session, ledger, unitTypeCount, side);
    }

    subtractSurvivors(session, ledger, unitTypeCount);

    for (unsigned i = 0; i < count; i++)
    {
        Fallen * item = &session->battle->fallen.at(i);
        session->battle->loss_order.at(i) = i;
        item->cell.x = word(reader);
        item->cell.y = static_cast<int16_t>(word(reader));
        item->x = word(reader);
        item->y = static_cast<int16_t>(word(reader));
        item->key = binary::signedDword(reader);
        item->frame = word(reader);

        if ((mapCell(&session->map, item->cell.x, item->cell.y) == nullptr) ||
            (binary::masked(item->frame, ~slot_rules::wreckVariation) != board::wreck) ||
            (item->x >= session->map.width * board::tilePixels) || (item->y < -map_limits::rowBias * board::tilePixels) ||
            (item->y >= session->map.height * board::tilePixels))
        {
            return false;
        }

        int k = 0;

        while ((k < unitTypeCount) && (ledger.at(k).unitType->key != item->key))
        {
            k++;
        }

        if ((k == unitTypeCount) || (--ledger.at(k).missing < 0))
        {
            return false;
        }

        const UnitType * unitType = ledger.at(k).unitType;

        if (((unitType->flags & unit_type_flag::kindMask) != unit_type_flag::infantry) &&
            (binary::masked(item->frame, slot_rules::coveredPose) != 0))
        {
            return false;
        }

        markWreck(&session->map, unitType, item->cell, item->frame);
    }

    /* A unit that reaches the map edge leaves no wreck. Its surviving members are removed
       without entries in the fallen list. Every missing member of a squad still on the map
       must be recorded. */
    for (int k = 0; k < unitTypeCount; k++)
    {
        const int size = squadSize(ledger.at(k).unitType);

        if (ledger.at(k).missing > ledger.at(k).absent * size)
        {
            return false;
        }
    }

    session->battle->recorded_count = session->battle->fallen_count = static_cast<int>(count);
    return !reader->failed;
}

bool readSnapshot(Reader * reader, FieldSnapshot & snapshot)
{
    for (auto & terrain : snapshot.terrain)
    {
        const unsigned value = dword(reader);

        if (value > slot_rules::lastTerrain)
        {
            return false;
        }

        terrain = static_cast<uint8_t>(value);
    }

    for (auto & height : snapshot.height)
    {
        const unsigned value = dword(reader);

        if (value > slot_rules::maximumHeight)
        {
            return false;
        }

        height = static_cast<uint8_t>(value);
    }

    return !reader->failed;
}

bool restoreField(Map & map, Pulse & field)
{
    // The initial pose on reload must not repeat the impact.
    field.phase = PulsePhase::Settling;

    if (field.vortex)
    {
        constexpr int vortexWeapon = 1069;

        if ((static_cast<unsigned>(field.state) >= board::dieSides) || (field.weapon->key != vortexWeapon))
        {
            return false;
        }

        field.action = 1;
        combat_effects::markVortex(map, field.center);
        return true;
    }

    if ((static_cast<unsigned>(field.state) > 4) || (field.radius != 2) ||
        (static_cast<unsigned>(field.direction) > slot_rules::lastHeading) || (field.weapon->key != slot_rules::pulseWeapon))
    {
        return false;
    }

    markPulseNeighbors(&map, field.center);
    return true;
}

} // namespace

bool combat_effects::loadFields(Game * game, Reader * reader, unsigned pending)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    const unsigned count = dword(reader);

    if (count > battle->pulses.size())
    {
        return false;
    }

    bool incoming = false;

    for (unsigned i = 0; i < count; i++)
    {
        Pulse * p = &battle->pulses.at(i);
        *p = {};

        const auto page = dword(reader);
        p->vortex = page == slot_rules::vortexPage;

        if (p->vortex ? (battle->vortexArt.front().front().count == 0)
                      : ((page != slot_rules::pulsePage) || (battle->pulse_art.front().front().count == 0)))
        {
            return false;
        }

        p->owner = binary::signedDword(reader);

        if (static_cast<unsigned>(p->owner) > 1)
        {
            return false;
        }

        incoming |= (game->shared_turn != 0) || (p->owner == session->turn);

        if (!readSnapshot(reader, p->snapshot) || (dword(reader) != static_cast<unsigned>(!p->vortex)))
        {
            return false;
        }

        p->marked = !p->vortex;
        p->center.x = word(reader);
        p->center.y = static_cast<int16_t>(word(reader));
        p->state = binary::signedDword(reader);

        if (!p->vortex)
        {
            p->radius = binary::signedDword(reader);
            p->direction = binary::signedDword(reader);
        }

        p->weapon = findWeapon(&game->catalog, word(reader));

        if (reader->failed || (mapCell(&session->map, p->center.x, p->center.y) == nullptr) || (p->weapon == nullptr) ||
            !restoreField(session->map, *p))
        {
            return false;
        }
    }

    battle->pulse_count = static_cast<int>(count);
    return !reader->failed && ((pending != field_action::turnEffects) || incoming);
}

namespace
{

/* Points, not elapsed turns, end combat. Allow long offensives but bound imported work:
   shield repair can roll once per elapsed round per shield. The review is numbered
   separately on return to side zero. */
int combatRoundLimit(const Session * session, bool regionalAutosave)
{
    if ((session->force_count != 0) && ((session->flags & ~match_flag::tacticalSave) == 0) && (session->stage >= 1) &&
        (session->stage <= slot_rules::defenseStage))
    {
        return slot_rules::campaignRounds;
    }

    if (regionalAutosave || ((session->force_count == 1) && (session->stage == 0U) &&
                             ((session->flags == 4) || (session->enemy_region == board::fortress))))
    {
        return slot_rules::siegeRounds;
    }

    return (session->force_count != 0) || ((session->flags & match_flag::opening) != 0) ? slot_rules::openingRounds
                                                                                        : slot_rules::trainingRounds;
}

bool checkBattleHeader(const Session * session, unsigned pending, unsigned fields, bool shared)
{
    if ((session->saved_bank >= 4) || (session->round < 1) || (static_cast<unsigned>(session->turn) > 1) ||
        ((session->turn != session->owner) && (pending == 0U) && !session->hotseat) ||
        (!shared && (session->turn == 0) && (session->round == 1) && (pending != 0U)) || (fields > 1))
    {
        return false;
    }

    // If the other player already passed, a shared round can restart on
    // the outgoing viewer's side. The new round still shows a player card.
    const bool sameViewer = shared && (session->round > 1) && (session->turn == 0) && (pending == field_action::handover);

    return !session->hotseat || sameViewer || ((pending == field_action::idle) == (session->turn == session->owner));
}

bool checkBattleMap(Session * session, bool quick, int regionId)
{
    const bool march = (session->force_count == 1) && (session->stage == 0U) && ((session->flags & 16U) == 0);
    const bool offensiveBattle = (session->flags == 4) && (session->stage >= 1) && (session->stage <= 8);

    if (march || offensiveBattle)
    {
        /* Multiple campaign regions use the same MPP. The battle header
           supplies the region index, independently of the regiment's home. */
        if ((regionId < 1) || (regionId > board::fortress))
        {
            return false;
        }

        const Region * field = &session->regions.at(regionId);
        const Region * home = &session->regions.at(session->roster.front().region);
        int i = 0;

        while ((i < slot_rules::mapChoices) && (home->neighbors.at(i) != regionId))
        {
            i++;
        }

        const auto stored = savedPath(session->saved_session);
        const std::string_view path{stored.data()};

        if ((i == slot_rules::mapChoices) || (field->enemy.detachmentCount == 0) ||
            (offensiveBattle && (field->retained_count != 1)) || std::cmp_not_equal(field->scenario, session->scenario) ||
            (path.size() < 4) || (path.substr(4) != field->map.data()))
        {
            return false;
        }
    }
    else if (quick ? ((regionId < 1) || (regionId > board::fortress)) : regionId != session->enemy_region)
    {
        return false;
    }

    return true;
}

bool checkBattleReview(const Session * session, unsigned review)
{
    if ((review > 1) || ((review != 0U) && !session->hotseat && ((session->turn != session->owner) || (session->round < 2))))
    {
        return false;
    }

    if (session->round > combatRoundLimit(session, false) + static_cast<int>((session->force_count != 0) && (review != 0U)))
    {
        return false;
    }

    return true;
}

bool readBattleEntities(Game * game, Reader * reader, Session * session, unsigned pending, bool quick, Region * region)
{
    if (!restoreStructures(reader, &session->map))
    {
        return false;
    }

    const unsigned objectives = dword(reader);

    if (quick)
    {
        if (objectives > slot_rules::objectiveLimit)
        {
            return false;
        }

        region->objective_count = objectives;
    }
    else if (objectives != region->objective_count)
    {
        return false;
    }

    /* Each loaded objective is prepended to the active list. The strategic
       pair order remains in the separate saved region suffix. */
    for (unsigned i = 0; i < region->objective_count; i++)
    {
        if (dword(reader) != 0U)
        {
            return false;
        }

        const unsigned x = dword(reader);
        const unsigned y = dword(reader);
        const unsigned owner = dword(reader);

        if (std::cmp_greater_equal(x, session->map.width) ||
            std::cmp_greater_equal(y, session->map.height - map_limits::rowBias) ||
            ((owner != UINT32_MAX) && ((!quick && (session->turn == 0) && (session->round == 1)) || (owner > 1))))
        {
            return false;
        }

        session->objective_owner.at(i) = owner == UINT32_MAX ? -1 : static_cast<int>(owner);
        region->objectives.at(i).front() = x;
        region->objectives.at(i).at(1) = y;
    }

    if ((dword(reader) != 2) || !readPlayer(game, reader, 0) || !readPlayer(game, reader, 1) || (session->count == 0) ||
        (session->units.front().side != 0) || !restorePassengers(session))
    {
        return false;
    }

    /* Reset the incoming force's engagement counters before the handover save. The outgoing
       force can still have contacts. */
    if ((pending == 0U) || (game->shared_turn != 0))
    {
        return true;
    }

    for (int i = 0; i < session->count; i++)
    {
        if ((session->units.at(i).side == session->turn) && (session->units.at(i).engagements != 0))
        {
            return false;
        }
    }

    return true;
}

bool restorePending(Session * session, unsigned pending, unsigned selected)
{
    if (pending == field_action::withdraw)
    {
        bool ready = false;

        for (int i = 0; i < session->count; i++)
        {
            const Unit * unit = &session->units.at(i);

            if ((unit->flags & slot_rules::withdrawMask) != slot_rules::withdrawState)
            {
                continue;
            }

            if ((unit->side != session->turn) || (unit->movement != 0) || (unit->snapFireShots != 0) || (unit->uses != 0))
            {
                return false;
            }

            ready = true;
        }

        if (!ready || (selected != 0U))
        {
            return false;
        }
    }

    return true;
}

bool restoreSelection(Session * session, unsigned pending, unsigned review, unsigned selected)
{
    if (selected != 0U)
    {
        int i = 0;

        while ((i < session->count) && (session->units.at(i).id != UnitId{selected - 1}))
        {
            i++;
        }

        /* Restoring an outgoing computer selection and ending the human
           turn without selecting a unit can carry it into the computer's
           final zero-point handover. Reviews also allow skipped turns. */
        const bool terminal = (review != 0U) || ((session->force_count != 0) && (session->turn != session->owner) &&
                                                 (((session->turn != 0) ? session->enemy_points : session->points) == 0));

        if ((i == session->count) || session->units.at(i).transportId ||
            ((!terminal || (pending != field_action::handover)) &&
             (session->units.at(i).side != (!session->hotseat && (pending == field_action::handover)
                                                ? static_cast<int>(session->turn == 0)
                                                : session->owner))))
        {
            return false;
        }

        session->selected = i;
    }

    return true;
}

bool restoreStrike(Reader & reader, Session & session, unsigned selected)
{
    const unsigned secondary = dword(&reader);
    const unsigned used = dword(&reader);
    const unsigned prior = dword(&reader);

    if (reader.failed || (secondary != 0U) || (used > 1U) || ((prior != 0U) && (used == 0U)))
    {
        return false;
    }

    auto & battle = *session.battle;
    battle.strikeUsed = used != 0U;

    if ((session.flags & match_flag::quickBattle) == 0)
    {
        return !battle.strikeUsed;
    }

    bool hasAircraft = false;

    for (int i = 0; i < session.count; i++)
    {
        const Unit & unit = session.units.at(i);

        if (((unit.flags & unit_flag::aircraft) == 0U) || ((unit.unitType->flags & unit_type_flag::strikeCraft) == 0U))
        {
            if ((prior != 0U) && (unit.id == UnitId{prior - 1}) && (unit.side == session.owner) && !unit.transportId)
            {
                battle.priorSelection = i;
            }

            continue;
        }

        hasAircraft |= unit.side == session.owner;

        if ((unit.flags & unit_flag::destroyed) != 0U)
        {
            continue;
        }

        if ((selected == 0U) || (i != session.selected) || (unit.side != session.owner) || (prior == 0U))
        {
            return false;
        }

        battle.sortie = &session.units.at(i);
    }

    return (!battle.strikeUsed || hasAircraft) && ((prior != 0U) == (battle.priorSelection >= 0)) &&
           ((prior != 0U) == (battle.sortie != nullptr));
}

bool prepareRestoredUnits(Game * game, const Reader * reader, Session * session)
{
    if (reader->failed || (reader->left < slot_rules::selectionBytes))
    {
        return false;
    }

    /* Every load needs one preparation pass. Entering the controller adds another, but a
       reload inside the battle loop returns directly to tactical play. */
    for (int pass = 0; pass < (session->resumed_loop ? 1 : 2); pass++)
    {
        for (int i = 0; i < session->count; i++)
        {
            scatterSquadMembers(&session->units.at(i), &game->rng);
        }
    }

    return true;
}

bool checkBattleFields(Session * session, unsigned fields, unsigned pending)
{
    if (fields != static_cast<unsigned int>(session->battle->fields))
    {
        if (fields == 0U)
        {
            return false;
        }

        int i = 0;

        while ((i < session->battle->fallen_count) && (session->battle->fallen.at(i).key != slot_rules::fieldUnit))
        {
            i++;
        }

        if (i == session->battle->fallen_count)
        {
            return false;
        }
    }

    /* Clear the saved action before tactical play. The turn owner and outgoing unit remain
       independently saved. */
    session->battle->pending = session->hotseat && ((session->turn != session->owner) || (pending == field_action::handover))
                                   ? field_action::handover
                                   : field_action::idle;
    return true;
}

bool restoreBattle(Game * game, Reader * reader)
{
    Session * session = &game->session;
    const unsigned viewer = dword(reader);

    if ((viewer > 1) ||
        (!session->hotseat && (viewer != static_cast<unsigned int>((session->flags & match_flag::defense) != 0))))
    {
        return false;
    }

    session->owner = static_cast<int>(viewer);
    const unsigned pending = dword(reader);

    if ((pending != field_action::idle) && (pending != field_action::withdraw) && (pending != field_action::handover) &&
        (pending != field_action::turnEffects))
    {
        return false;
    }

    session->action_mode = binary::signedDword(reader);

    if ((static_cast<unsigned>(session->action_mode) > 1) || (dword(reader) != 0U))
    {
        return false;
    }

    const unsigned mask = dword(reader);

    while ((session->saved_bank < 4) && (mask != weapon_bank::mask(session->saved_bank)))
    {
        session->saved_bank++;
    }

    session->round = binary::signedDword(reader);
    session->turn = binary::signedDword(reader);
    const unsigned fields = dword(reader);

    if (!checkBattleHeader(session, pending, fields, game->shared_turn != 0))
    {
        return false;
    }

    const bool quick = (session->flags & match_flag::quickBattle) != 0;
    const int regionId = binary::signedDword(reader);

    if (!checkBattleMap(session, quick, regionId))
    {
        return false;
    }

    session->enemy_region = regionId;
    const unsigned review = dword(reader);

    if (!checkBattleReview(session, review))
    {
        return false;
    }

    session->review = static_cast<int>(review);
    session->zoom = binary::signedDword(reader);
    Region * region = quick ? &session->skirmish : &session->regions.at(session->enemy_region);

    if (((session->zoom != board::fullZoom) && (session->zoom != 4)) ||
        !loadMap(game->root, quick ? session->quick_map.data() : region->map.data(), &session->map))
    {
        return false;
    }

    if (!readBattleEntities(game, reader, session, pending, quick, region))
    {
        return false;
    }

    if ((session->review != 0) && (session->points != 0) && (session->enemy_points != 0))
    {
        return false;
    }

    const unsigned selected = dword(reader);

    if (!restorePending(session, pending, selected))
    {
        return false;
    }

    if (!restoreSelection(session, pending, review, selected))
    {
        return false;
    }

    if (!trainingResources(game) || !prepareBattle(game) || !restoreStrike(*reader, *session, selected) ||
        !prepareRestoredUnits(game, reader, session) || !combat_effects::loadFields(game, reader, pending) ||
        !readFallen(session, reader))
    {
        return false;
    }

    /* A null saved pointer is distinct from the first unit of side zero. */
    session->battle->no_selection = (selected == 0U);

    /* Recompute the field flag on entry. The saved flag describes the previous setup, even if
       its last Dragster has since been destroyed. Never animate an attachment for a wreck. */
    return checkBattleFields(session, fields, pending);
}

/* These are independent of the regiments on the map. Check every nested member before
   retaining the original packed record for resave. */
bool readReserves(Game * game, Reader * reader)
{
    Session * session = &game->session;
    ReserveList * list = &session->reserves;
    const unsigned count = dword(reader);

    if (reader->failed || (count > game_limits::reserveEntries))
    {
        return false;
    }

    for (unsigned j = 0; j < count; j++)
    {
        const uint8_t * start = reader->p;
        Regiment reserve{};

        if (!readRegionalCompany(reader, &reserve, 0, start, &game->catalog) || (reserve.cursor.front() >= 4) ||
            (reserve.next_serial.front() == 0U))
        {
            return false;
        }

        std::array<bool, UINT8_MAX + 1> seen{};

        for (int i = 0; i < reserve.detachmentCount; i++)
        {
            const auto serial = reserve.serial.at(i);

            if (seen.at(serial) || (serial == 0) || (serial >= reserve.next_serial.front()) || (reserve.strength.at(i) == 0) ||
                (reserve.experience.at(i) > 2))
            {
                return false;
            }

            seen.at(serial) = true;
        }

        auto & company = list->records.emplace_back();
        company.bytes.assign(start, reader->p);
        company.header = company.bytes.front() + 2U + company.bytes.at(company.bytes.front() + 1U);
        const auto home = company.bytes.at(company.header + reg::companyBytes - 1);

        if ((home != UINT8_MAX) && (home >= map_limits::regionCount))
        {
            return false;
        }
    }

    DetachmentList * loose = &session->reserve_detachments;
    loose->count = dword(reader);

    if (reader->failed || (loose->count > sizeof loose->records / sizeof *loose->records.data()))
    {
        return false;
    }

    for (unsigned j = 0; j < loose->count; j++)
    {
        const auto item = reader->remaining();

        if (!readDetachment(reader, nullptr, 0, 0, nullptr, &game->catalog) || (item.front() > 2) ||
            (storage::at(item, reserve_field::strength) == 0U))
        {
            return false;
        }

        memcpy(loose->records.at(j).data(), item.data(), reg::detachmentBytes);
    }

    return true;
}

bool readHuman(Game * game, Reader * reader, int side)
{
    Session * session = &game->session;
    PlayerRoster * roster = &session->roster.at(side);
    const auto header = reader->remaining();
    const uint8_t * start = header.data();
    Regiment army = {};

    if (!readRegiment(reader, &army, &game->catalog) || (army.detachmentCount == 0) ||
        (storage::at(header, reg::cursor) >= 4) ||
        ((storage::at(header, reg::presence) & binary::bit(storage::at(header, reg::cursor))) == 0))
    {
        return false;
    }

    Reader * packed = (side != 0) ? &session->second_army : &session->saved_army;
    *packed = Reader{.p = start, .left = static_cast<size_t>(reader->p - start), .failed = false};
    session->companies.at(side) = army.companies;
    roster->mask = storage::at(header, reg::presence);

    if (side == 0)
    {
        memcpy(session->report.labels.data(), army.labels.data(), sizeof session->report.labels);
    }

    for (int i = 0; i < 4; i++)
    {
        memcpy(roster->leader.at(i).data(), army.leaders.at(i).data(), record_size::titleBytes);
    }

    for (int i = 0; i < army.detachmentCount; i++)
    {
        const DetachmentCard * card = findDetachmentCard(&game->catalog, army.keys.at(i));

        if ((card == nullptr) || (card->count == 0) || std::cmp_not_equal(card->count, army.strength.at(i)))
        {
            return false;
        }

        ((side != 0) ? session->opponent : session->local).at(i) = card;

        if (side != 0)
        {
            session->enemyDetachmentSlot.at(i) = army.slots.at(i);
        }
        else
        {
            session->localDetachmentSlot.at(i) = army.slots.at(i);
        }

        session->detachmentCompany.at(side).at(i) = army.company.at(i);
        roster->serial.at(i) = army.serial.at(i);
        memcpy(roster->names.at(i).data(), army.names.at(i).data(), sizeof roster->names.at(i));
    }

    return true;
}

/* Quick Battle has four independent roster presence words in place of the region table and
   reserves. A computer has only the tactical list. Retain each human's packed record,
   including its grid. */
bool readSkirmish(Game * game, Reader * reader, unsigned scenario)
{
    Session * session = &game->session;
    const unsigned edge = scenario >> 8U & 15U;

    if ((session->flags != slot_rules::quickSave) ||
        ((session->side != faction_id::imperial) && (session->side != faction_id::ork)) ||
        (static_cast<unsigned>(session->budget) > slot_rules::maxBudget) || (scenario < slot_rules::firstSkirmish) ||
        (scenario >= slot_rules::pastSkirmish) || ((scenario & slot_rules::scenarioMask) != 0U) || (edge < 1) || (edge > 4))
    {
        return false;
    }

    const auto stored = savedPath(session->saved_session);
    const std::string_view path{stored.data()};
    constexpr std::string_view directory = "mpp\\";
    constexpr std::string_view extension = ".MPP";

    if (!path.starts_with(directory) || !path.ends_with(extension))
    {
        return false;
    }

    const auto name = path.substr(directory.size());

    if ((name.size() <= extension.size()) || (name.size() >= session->quick_map.size()) ||
        (name.find_first_of("/\\:") != std::string_view::npos))
    {
        return false;
    }

    memcpy(session->quick_map.data(), name.data(), name.size() + 1);
    session->scenario = static_cast<int>(scenario);

    if ((dword(reader) != 1) || !readHuman(game, reader, 0))
    {
        return false;
    }

    const unsigned second = dword(reader);

    if ((second > 1) || ((second != 0U) && !readHuman(game, reader, 1)))
    {
        return false;
    }

    session->hotseat = (second != 0U);

    for (int i = 2; i < 4; i++)
    {
        if (dword(reader) != 0U)
        {
            return false;
        }
    }

    return !reader->failed && restoreBattle(game, reader);
}

/* Regional saves use the previous battlefield's name even after changing
   regiments. Validate the earned chain independently of the selection. */
struct Offensive
{
    int region{};
    const char * map{};
    unsigned scene{};
};

const auto offensive = std::to_array<Offensive>({
    {.region = 1, .map = "STARPORT.MPP", .scene = 0},
    {.region = 2, .map = "B_ARID1.MPP", .scene = 0},
    {.region = 5, .map = "GENINDA1.MPP", .scene = 1024},
    {.region = 8, .map = "FARM01.MPP", .scene = 256},
    {.region = 16, .map = "CAPITAL2.MPP", .scene = 512},
    {.region = 14, .map = "URBAN00.MPP", .scene = 0},
    {.region = 28, .map = "C_CITYA2.MPP", .scene = 0},
    {.region = 29, .map = "D_URBAN.MPP", .scene = 0},
    {.region = 34, .map = "CITY_A1A.MPP", .scene = 0},
});

int offensiveTurn(const char * map)
{
    for (size_t i = 1; i < offensive.size(); i++)
    {
        if (strcmp(map, offensive.at(i).map) == 0)
        {
            return static_cast<int>(i);
        }
    }

    return 0;
}

/* After income, a regiment can spend its renewed action by moving to a
   friendly neighbor instead of fighting. Check both the link and the
   conquest history; an empty off-map reserve is not a destination. */
bool friendlyStep(const Session * session, int origin, int target, int conquered)
{
    if ((target < 0) || (target >= slot_rules::regionLimit) || (session->regions.at(target).enemy.companies != 0U) ||
        (session->regions.at(target).retained_count != 1) || (session->regions.at(target).retained.left != reg::bytes))
    {
        return false;
    }

    bool held = target == 0;

    for (int i = 0; i <= conquered; i++)
    {
        if (offensive.at(i).region == target)
        {
            held = true;
        }
    }

    if (!held)
    {
        return false;
    }

    for (int i = 0; i < board::directions; i++)
    {
        if (session->regions.at(origin).neighbors.at(i) == target)
        {
            return true;
        }
    }

    return false;
}

/* Both regiments of a stacked region survive in the file regardless of which is selected.
   They must share the deployment grid. */
bool splitMobile(Game * game, int index, int kind)
{
    Region * region = &game->session.regions.at(index);
    Reader raw = region->retained;
    Regiment resident = {};
    Regiment mobile = {};

    if ((region->retained_count != slot_rules::stackedRegion) || !readRegiment(&raw, &resident, &game->catalog) ||
        (raw.left < reg::bytes) || std::cmp_not_equal(storage::at(region->retained.remaining(), reg::region), index) ||
        (storage::at(region->retained.remaining(), reg::actions) != 1) ||
        std::cmp_not_equal(storage::at(raw.remaining(), reg::region), index) ||
        std::cmp_not_equal(storage::at(raw.remaining(), reg::actions), kind) ||
        (memcmp(region->retained.remaining().subspan(reg::grid).data(),
                raw.remaining().subspan(reg::grid).data(),
                reg::gridBytes) != 0))
    {
        return false;
    }

    region->retained.left -= raw.left;
    region->mobile = raw;
    region->mobile_kind = kind;

    if (!readRegiment(&raw, &mobile, &game->catalog) || (raw.left != 0U) || (mobile.detachmentCount == 0))
    {
        return false;
    }

    region->mobileCardKey = mobile.keys.at(mobile.detachmentCount - 1);
    region->enemy = resident;
    return true;
}

bool readStrategicMapHeader(Session * session, Reader & tail)
{
    session->scenes_requested = dword(&tail);
    const auto flags = tail.read(session->unlocks.size());

    if (!flags)
    {
        return false;
    }

    for (int i = 0; i < 3; i++)
    {
        session->targets.at(i) = byte(&tail);
    }

    if (word(&tail) != save_format::initialStrength)
    {
        return false;
    }

    for (const auto flag : *flags)
    {
        if (flag > 1)
        {
            return false;
        }
    }

    memcpy(session->unlocks.data(), flags->data(), flags->size());
    session->stage = byte(&tail);
    session->substep = byte(&tail);

    return tail.left == game_limits::campaignPathBytes + sizeof(uint32_t);
}

bool checkCounterStage(const Session * session, bool defended)
{
    return (session->stage == save_format::targetStage) && (session->substep == 1) &&
           (session->targets.front() == (defended ? 0 : slot_rules::frontier)) && (session->targets.at(1) == 1) &&
           (session->targets.at(2) == 1);
}

bool checkDefenseStage(const Session * session, bool defended, bool siege)
{
    const bool validStage =
        defended ? (session->stage >= slot_rules::defenseStage) && (session->stage <= slot_rules::lastDefenseStage)
                 : (session->stage == save_format::targetStage) || (siege && (session->stage == slot_rules::defenseStage));
    return validStage && (session->substep == 0U) && (session->targets.front() == (defended ? 0 : slot_rules::frontier)) &&
           (session->targets.at(1) == 1) && (session->targets.at(2) == 1) && ((session->scenes_seen & 2U) != 0U);
}

bool checkCapturedRegions(Session * session, bool tactical, bool defended, bool captured, int capturedTurn, unsigned victory)
{
    for (int i = 1; (victory != 0U) && (i <= capturedTurn); i++)
    {
        const Region * held = &session->regions.at(offensive.at(i).region);
        const unsigned scene = offensive.at(i).scene;

        if ((held->enemy.companies != 0U) || (held->retained.left != reg::bytes) ||
            (strcmp(held->map.data(), offensive.at(i).map) != 0) || (held->garrison.p != nullptr) ||
            ((scene != 0U) && (((session->scenes_seen & scene) == 0U) || ((session->scenes_requested & scene) == 0U))))
        {
            return false;
        }
    }

    if ((tactical || captured) && ((strcmp(session->regions.at(1).map.data(), "STARPORT.MPP") != 0) ||
                                   (session->regions.at(1).scenario != slot_rules::frontierScenario) ||
                                   (session->regions.front().neighbors.front() != 1)))
    {
        return false;
    }

    if (captured && ((session->regions.at(1).enemy.companies != 0U) || (session->regions.at(1).garrison.p != nullptr) ||
                     (session->regions.at(1).retained.left != reg::bytes) || ((session->scenes_seen & 2U) == 0U)))
    {
        return false;
    }

    if (std::cmp_not_equal(session->regions.front().scenario,
                           defended ? slot_rules::defenseScenario : slot_rules::frontierScenario) ||
        (strcmp(session->regions.front().map.data(), "INTRO1.MPP") != 0) || (session->regions.front().enemy.companies != 0U) ||
        ((session->scenes_seen & 1U) == 0U) || (session->regions.front().retained.left != reg::bytes))
    {
        return false;
    }

    return true;
}

bool checkRegionNames(Session * session)
{
    for (int i = 0; i < map_limits::regionCount; i++)
    {
        const Region * item = &session->regions.at(i);

        if (((i < slot_rules::regionLimit) && ((static_cast<unsigned>(item->x) >= slot_rules::strategicMapWidth) ||
                                               (static_cast<unsigned>(item->y) >= slot_rules::strategicMapHeight))) ||
            (item->stacked != (binary::masked(item->retained_count, reg::stacked) != 0)) ||
            (item->enemies != binary::masked(item->retained_count, reg::countMask)) ||
            (strpbrk(item->map.data(), "/\\:") != nullptr) || (strstr(item->map.data(), "..") != nullptr))
        {
            return false;
        }

        for (unsigned j = 0; j < item->objective_count; j++)
        {
            if ((item->objectives.at(j).front() >= slot_rules::mapExtent) ||
                (item->objectives.at(j).at(1) >= slot_rules::mapExtent))
            {
                return false;
            }
        }

        for (int j = 0; j < board::directions; j++)
        {
            if ((session->regions.at(i).neighbors.at(j) < -1) ||
                (session->regions.at(i).neighbors.at(j) >= map_limits::regionCount))
            {
                return false;
            }
        }
    }

    return true;
}

bool restoreGarrisons(Game * game,
                      Session * session,
                      bool counter,
                      bool defended,
                      bool reserve,
                      bool fightingGuard,
                      int fortressRegion)
{
    if ((session->regions.at(slot_rules::regionLimit).enemies != 0U) ||
        (session->regions.at(slot_rules::reserveRegion).retained_count != static_cast<int>(counter)) ||
        (counter && (session->regions.at(slot_rules::reserveRegion).enemy.detachmentCount == 0)))
    {
        return false;
    }

    if (!defended && ((session->regions.at(slot_rules::frontier).scenario != slot_rules::defenseScenario) ||
                      (strcmp(session->regions.at(board::fortress).map.data(), "ORKHULK1.MPP") != 0) ||
                      (session->regions.at(board::fortress).enemy.detachmentCount == 0)))
    {
        return false;
    }

    /* After defending Zhukov the second reserve leaves the fortress
       and makes one hop toward the regiment per income turn. */
    const int garrison = defended || reserve || fightingGuard ? fortressRegion : -1;
    int stacked = counter ? session->enemy_region : garrison;

    if (defended && !counter)
    {
        for (int turn = slot_rules::defenseStage; std::cmp_less_equal(turn, session->stage); turn++)
        {
            stacked = regionHop(session, stacked, session->targets.front());

            if ((stacked < 0) || (stacked >= slot_rules::regionLimit))
            {
                return false;
            }
        }
    }

    for (int i = 0; i < slot_rules::regionLimit; i++)
    {
        const Region * region = &session->regions.at(i);

        if (region->retained_count != (i == stacked ? slot_rules::stackedRegion : 1))
        {
            return false;
        }

        if (region->stacked && !counter && !splitMobile(game, i, slot_rules::mobileGuard))
        {
            return false;
        }
    }

    return true;
}

bool restoreEnemyForce(Game * game, bool counter, bool fightingGuard, Region * last)
{
    if (fightingGuard || counter)
    {
        /* The resident stream must survive the mobile battle for settlement. */
        Reader raw = last->mobile;

        if ((fightingGuard && (last->enemy.detachmentCount == 0)) || !readRegiment(&raw, &last->enemy, &game->catalog) ||
            (raw.left != 0U))
        {
            return false;
        }
    }

    return true;
}

void updateRearForce(bool attacking, int capturedTurn, int i, int & region, int & actions)
{
    if ((attacking || (capturedTurn > 4)) && (i == 2))
    {
        region = slot_rules::rearRegion;
        actions = 1;
    }
}

bool checkForceHome(const Session * session, const CampaignForce * force)
{
    const int home = force->roster.region;
    return (home <= 1) && ((session->stage != 1) || (force->actions == home)) &&
           ((home != 0) || friendlyStep(session, 1, home, 0));
}

bool checkMarchHome(Session * session, bool march, const CampaignForce * force)
{
    if (march)
    {
        const int home = force->roster.region;

        if ((home < 1) || (home > board::fortress) || (session->regions.at(home).enemy.companies != 0U) ||
            (session->regions.at(home).retained.left != reg::bytes))
        {
            return false;
        }
    }

    return true;
}

bool checkForceStatus(CampaignForce * force)
{
    for (int j = 0; (j < board::detachmentSlots) && (force->cards.at(j) != nullptr); j++)
    {
        if (std::cmp_not_equal(force->roster.strength.at(j), force->cards.at(j)->count))
        {
            return false;
        }
    }

    return true;
}

bool findDefendingForce(Session * session, unsigned index)
{
    for (int i = 0; i < session->force_count; i++)
    {
        if (session->forces.at(i).actions != static_cast<int>(std::cmp_not_equal(i, index)))
        {
            return false;
        }
    }

    return true;
}

bool selectDefendingForce(Session * session, bool counter, bool reserve, unsigned index)
{
    if (counter)
    {
        /* The attacker is side zero. Keep the strategic index and its
           sparse slots, but validate the defending detachments on side one. */
        if (index != static_cast<unsigned>(reserve))
        {
            return false;
        }

        const CampaignForce * force = &session->forces.at(index);
        session->roster.at(1) = force->roster;
        session->companies.at(1) = force->companies;
        session->opponent = force->cards;
        memcpy(session->detachmentCompany.at(1).data(), force->company.data(), sizeof force->company);

        for (int i = 0; i < board::detachmentSlots; i++)
        {
            session->enemyDetachmentSlot.at(i) = force->slots.at(i);
        }

        session->local.fill(nullptr);
    }

    return true;
}

// Save flags alone are ambiguous: map, campaign stage and force state
// distinguish an attack in progress from a settled strategic turn.
struct CampaignLoad
{
    bool tactical{};
    bool counter{};
    bool defended{};
    bool march{};
    bool captured{};
    bool reserve{};
    bool siege{};
    bool attacking{};
    int fieldTurn{};
    int capturedTurn{};
    bool fightingGuard{};
    bool regional{};
    bool arid{};
    unsigned victory{};
};

bool identifyCampaign(const Session * session, unsigned scenario, const char * map, CampaignLoad & load)
{
    load.counter = (session->flags & match_flag::defense) != 0;
    load.defended = ((session->flags == 0) || (session->flags == slot_rules::reinforcedDefenseSave)) &&
                    (scenario == slot_rules::defenseScenario) && (strcmp(map, "INTRO1.MPP") == 0);
    load.march = ((session->flags & ~match_flag::tacticalSave) == 0) && (session->stage == 0U) && (session->budget == 0) &&
                 (session->scenes_seen == 3) && (session->scenes_requested == 0U) && (session->substep == UINT8_MAX);
    load.captured = !load.march && !load.defended && ((session->flags & slot_rules::reinforcedFlag) == 0);
    load.reserve = ((session->flags == 0) || (session->flags == slot_rules::defenseSave)) &&
                   (scenario == slot_rules::defenseScenario) && (strcmp(map, "CITY_A1A.MPP") == 0);

    if (load.counter && !load.defended && !load.reserve)
    {
        return false;
    }

    load.siege = !load.march && ((session->flags & ~match_flag::tacticalSave) == 0) && (scenario == slot_rules::defaultMap) &&
                 (strcmp(map, "ORKHULK1.MPP") == 0);

    return true;
}

bool identifyOffensive(const Session * session, unsigned scenario, const char * map, CampaignLoad & load)
{
    /* An attack spends the regiment's action before battle. Its home, victory flags and scene
       masks still describe the last conquest. Only settlement transfers the target garrison
       and moves the force. */
    /* The stage determines the previous conquests. The objective of
       this attack is encoded separately in the load.tactical header. For
       example, Stavok and Saratov both use FARM01.MPP. */
    load.attacking = (session->flags == 4) && !load.march && !load.siege;

    if (load.attacking && ((session->stage < 1) || (session->stage > slot_rules::lastOffensiveStage)))
    {
        return false;
    }

    load.fieldTurn = load.attacking ? session->stage : 0;

    if (!load.attacking && load.captured && !load.siege)
    {
        load.fieldTurn = offensiveTurn(map);
    }

    /* The first load.victory at the fortress removes its mobile guard. The
       regiment and the last conquered region are still at Konovof. */
    load.capturedTurn = load.siege ? offensiveTurn("CITY_A1A.MPP") : load.fieldTurn - static_cast<int>(load.attacking);
    load.fightingGuard = load.siege && load.tactical && (session->stage == save_format::targetStage);
    load.regional = load.siege || (load.fieldTurn != 0);

    if (load.regional && !load.attacking && !load.reserve && !load.siege &&
        (scenario != (offensive.at(load.fieldTurn).region == slot_rules::frontier
                          ? static_cast<unsigned>(slot_rules::frontierScenario)
                          : static_cast<unsigned>(slot_rules::defaultMap))))
    {
        return false;
    }

    load.arid = load.capturedTurn == 1;

    return true;
}

bool checkCampaignStage(const Session * session, unsigned scenario, const CampaignLoad & load)
{
    if ((session->difficulty != slot_rules::campaignDifficulty) || (session->side != faction_id::imperial) ||
        (session->budget < 0))
    {
        return false;
    }

    if (load.counter)
    {
        if (!checkCounterStage(session, load.defended))
        {
            return false;
        }
    }
    else if (load.defended || load.reserve || load.siege)
    {
        if (!checkDefenseStage(session, load.defended, load.siege))
        {
            return false;
        }
    }
    else if ((!load.regional && !(load.march && load.tactical) &&
              ((scenario != slot_rules::frontierScenario) ||
               (session->stage > ((session->flags == slot_rules::reinforced) || (load.captured && !load.tactical)
                                      ? slot_rules::lastOffensiveStage
                                      : 1)))) ||
             (load.regional &&
              (std::cmp_less(session->stage, load.capturedTurn) || (session->stage > load.capturedTurn + 1))) ||
             (session->substep != UINT8_MAX))
    {
        return false;
    }

    return true;
}

bool readCampaignOutcome(Game * game, Reader * reader, Reader & tail, unsigned scenario, CampaignLoad & load)
{
    Session * session = &game->session;
    load.victory = byte(&tail);
    const unsigned noLeader = byte(&tail);

    if ((load.victory > 1) || (noLeader > 1) || (word(&tail) != 0U) || (load.attacking && (load.victory == 0U)) ||
        (load.arid ? noLeader != load.victory
                   : ((load.victory == 0U) ||
                      (noLeader != static_cast<unsigned int>((load.capturedTurn == slot_rules::firstReinforcement) ||
                                                             (load.siege && !load.fightingGuard))))) ||
        !readRegions(reader, session->regions, &game->rng, &game->catalog))
    {
        return false;
    }

    session->region_count = map_limits::regionCount;
    session->scenario = static_cast<int>(scenario);
    session->victory = (load.victory != 0U);
    session->no_leader = (noLeader != 0U);

    return true;
}

bool restoreDefenders(Game * game, const CampaignLoad & load, Region * last, int fortressRegion)
{
    Session * session = &game->session;

    if (load.defended || load.reserve || load.siege)
    {
        if (!restoreGarrisons(game, session, load.counter, load.defended, load.reserve, load.fightingGuard, fortressRegion))
        {
            return false;
        }

        if (!restoreEnemyForce(game, load.counter, load.fightingGuard, last))
        {
            return false;
        }
    }

    return true;
}

bool restoreCampaignRegions(Game * game, const CampaignLoad & load, const char * map, unsigned scenario)
{
    Session * session = &game->session;
    constexpr int fortressRegion = 35;

    if (load.counter)
    {
        session->enemy_region = session->targets.front();
    }
    else if (load.siege)
    {
        session->enemy_region = fortressRegion;
    }
    else if (load.regional)
    {
        session->enemy_region = offensive.at(load.fieldTurn).region;
    }
    else
    {
        session->enemy_region = static_cast<int>(load.tactical || load.captured);
    }

    Region * last = &session->regions.at(session->enemy_region);

    if (load.counter && !splitMobile(game, session->enemy_region, slot_rules::mobileAttack))
    {
        return false;
    }

    if (!load.attacking && !(load.march && load.tactical) &&
        ((strcmp(map, last->map.data()) != 0) || (last->scenario != scenario)))
    {
        return false;
    }

    if (load.arid && !load.attacking &&
        ((strcmp(last->map.data(), "B_ARID1.MPP") != 0) || (session->regions.at(1).neighbors.at(1) != 2) ||
         ((load.victory != 0U) ? (last->enemy.companies != 0U) || (last->retained.left != reg::bytes)
                               : (last->enemy.companies == 0U))))
    {
        return false;
    }

    if (!checkCapturedRegions(session, load.tactical, load.defended, load.captured, load.capturedTurn, load.victory))
    {
        return false;
    }

    if (!checkRegionNames(session))
    {
        return false;
    }

    if (!restoreDefenders(game, load, last, fortressRegion))
    {
        return false;
    }

    return true;
}

void expectedForce(const Session * session, const CampaignLoad & load, int i, int & region, int & actions)
{
    region = load.regional && (i != 0) ? session->enemy_region : static_cast<int>(load.captured);
    actions = load.captured ? session->stage : static_cast<int>(!load.tactical);

    if (load.regional)
    {
        actions = static_cast<int>((i == 0) || std::cmp_greater(session->stage, load.capturedTurn));
    }

    if (load.counter)
    {
        actions = 1;
    }
    else if (load.attacking)
    {
        if (i == 1)
        {
            region = offensive.at(load.capturedTurn).region;
        }
    }
    else if (load.siege && (i == 1))
    {
        region = slot_rules::frontier;
        actions = static_cast<int>((session->stage == slot_rules::defenseStage) && !load.tactical);
    }

    updateRearForce(load.attacking, load.capturedTurn, i, region, actions);
}

bool readCampaignForce(Game * game, Reader * reader, const CampaignLoad & load, int i)
{
    Session * session = &game->session;
    CampaignForce * force = &session->forces.at(i);
    int region{};
    int actions{};
    expectedForce(session, load, i, region, actions);

    if (!readForce(force, reader, &game->catalog))
    {
        return false;
    }

    /* Both armies finish the first conquest in Kotslev with no
       action. One income later, moving to Zhukov requires changing
       BOTH the location and action. Later turns can renew in place. */
    if (load.captured && !load.regional && !load.tactical && (load.victory != 0U) && (session->stage != 0U))
    {
        if (!checkForceHome(session, force))
        {
            return false;
        }
    }
    else if (((!load.attacking && (force->actions != actions)) ||
              (!load.march && std::cmp_not_equal(force->roster.region, region))) &&
             (!load.regional || load.tactical || (load.victory == 0U) || load.siege || load.reserve || (actions == 0) ||
              (force->actions != 0) || !friendlyStep(session, region, force->roster.region, load.capturedTurn)))
    {
        return false;
    }

    if (!checkMarchHome(session, load.march, force))
    {
        return false;
    }

    if ((!load.regional || (i != 1)) && !checkForceStatus(force))
    {
        return false;
    }

    return true;
}

bool readCampaignForces(Game * game, Reader * reader, const CampaignLoad & load)
{
    Session * session = &game->session;
    const int earlyForces = 1 + static_cast<int>(load.captured && (load.victory != 0U));
    session->force_count = load.capturedTurn >= 4 ? 3 : earlyForces;

    if (dword(reader) != static_cast<unsigned>(session->force_count))
    {
        return false;
    }

    for (int i = 0; i < session->force_count; i++)
    {
        if (!readCampaignForce(game, reader, load, i))
        {
            return false;
        }
    }

    return true;
}

bool selectCampaignForce(Game * game, Reader * reader, const CampaignLoad & load)
{
    Session * session = &game->session;

    if (!readReserves(game, reader))
    {
        return false;
    }

    const unsigned index = dword(reader);

    if (reader->failed || std::cmp_greater_equal(index, session->force_count) || (load.siege && load.tactical && (index != 1)))
    {
        return false;
    }

    /* All other regiments still have their action. A newly
       awarded regiment may lead instead of the veteran column. */
    if (load.attacking && !findDefendingForce(session, index))
    {
        return false;
    }

    selectForce(session, static_cast<int>(index));

    if (!selectDefendingForce(session, load.counter, load.reserve, index))
    {
        return false;
    }

    if (load.tactical)
    {
        return restoreBattle(game, reader);
    }

    return (reader->left == 0U) && openStrategicMap(game, false);
}

bool readStrategicMap(Game * game, Reader * reader, unsigned scenario)
{
    Session * session = &game->session;
    CampaignLoad load{};
    load.tactical = (session->flags & match_flag::tacticalSave) != 0;
    Reader tail = session->saved_session;
    session->scenes_seen = dword(&tail);

    if (!readStrategicMapHeader(session, tail))
    {
        return false;
    }

    const auto stored = savedPath(tail);
    const std::string_view path{stored.data()};

    if (!path.starts_with("mpp\\") || (path.size() == game_limits::campaignPathBytes))
    {
        return false;
    }

    /* CITY_A1A and the opening maps share scenario 811. Identify the
       offensive by its saved filename, then check the region's scenario. */
    const char * map = path.substr(4).data();

    if (!identifyCampaign(session, scenario, map, load))
    {
        return false;
    }

    if (!identifyOffensive(session, scenario, map, load))
    {
        return false;
    }

    if (!checkCampaignStage(session, scenario, load))
    {
        return false;
    }

    if (!readCampaignOutcome(game, reader, tail, scenario, load))
    {
        return false;
    }

    if (!restoreCampaignRegions(game, load, map, scenario))
    {
        return false;
    }

    if (!readCampaignForces(game, reader, load))
    {
        return false;
    }

    return selectCampaignForce(game, reader, load);
}

bool readCampaign(Game * game, Reader * reader, unsigned scenario)
{
    Session * session = &game->session;
    session->restored = true;
    /* Even Quick Battle initializes reserves, despite having no list payload. */
    session->reserves.initialized = session->reserve_detachments.initialized = true;

    if ((session->flags & match_flag::quickBattle) != 0)
    {
        return readSkirmish(game, reader, scenario);
    }

    session->difficulty = binary::signedDword(reader);

    if (((session->flags & ~slot_rules::reinforcedMask) == 0) || (session->flags == slot_rules::defenseSave) ||
        (session->flags == slot_rules::reinforcedDefenseSave))
    {
        return readStrategicMap(game, reader, scenario);
    }

    const bool opening = session->flags == 5;

    if (opening ? ((session->budget != 0) || (session->difficulty != slot_rules::campaignDifficulty))
                : ((session->flags != slot_rules::trainingSave) || (session->difficulty != slot_rules::trainingDifficulty)))
    {
        return false;
    }

    if ((session->side != faction_id::imperial) || !readRegions(reader, session->regions, &game->rng, &game->catalog))
    {
        return false;
    }

    session->region_count = map_limits::regionCount;
    session->enemy_region = opening ? 0 : save_format::trainingRegion;
    const Region * region = battleRegion(session);
    const std::string_view map = opening ? "mpp\\INTRO1.MPP" : "mpp\\B_ARID1.MPP";

    if ((scenario != region->scenario) || (region->map.data() != map.substr(4)) ||
        (savedPath(session->saved_session).data() != map))
    {
        return false;
    }

    session->scenario = static_cast<int>(scenario);

    if (dword(reader) != 1)
    {
        return false;
    }

    const auto header = reader->remaining();
    const uint8_t * start = header.data();
    Regiment army = {};

    if (!readRegiment(reader, &army, &game->catalog) || (army.detachmentCount != (opening ? 4 : 3)) ||
        (storage::at(header, reg::presence) != 1) ||
        std::cmp_not_equal(storage::at(header, reg::region), session->enemy_region) || !trainingCards(session, &game->catalog))
    {
        return false;
    }

    session->saved_army = Reader{.p = start, .left = static_cast<size_t>(reader->p - start), .failed = false};
    session->roster.front().mask = storage::at(header, reg::presence);
    memcpy(session->report.labels.data(), army.labels.data(), sizeof army.labels);
    memcpy(session->roster.front().leader.front().data(), army.leaders.front().data(), sizeof army.leaders.front());
    memcpy(session->roster.front().names.data(), army.names.data(), sizeof army.names);
    memcpy(session->roster.front().serial.data(), army.serial.data(), sizeof army.serial);

    for (int i = 0; i < army.detachmentCount; i++)
    {
        if ((army.keys.at(i) != session->local.at(i)->key) ||
            std::cmp_not_equal(army.slots.at(i), session->localDetachmentSlot.at(i)) ||
            std::cmp_not_equal(army.strength.at(i), session->local.at(i)->count))
        {
            return false;
        }
    }

    if (!readReserves(game, reader) || (dword(reader) != 0U) || reader->failed)
    {
        return false;
    }

    return restoreBattle(game, reader);
}

/* Borrow the file while constructing a private session. The caller
   transfers ownership only when publishing a successful load. */
std::unique_ptr<Game> stageSlot(Game * g, File file, bool validating)
{
    Reader reader = {.p = file.bytes, .left = file.size, .failed = false};
    take(&reader, record_size::titleBytes);
    const unsigned version = dword(&reader);
    const unsigned battleHint = dword(&reader);
    const unsigned scenario = dword(&reader);
    const int budget = binary::signedDword(&reader);
    const int side = binary::signedDword(&reader);
    const int flags = binary::signedDword(&reader);

    /* A short read could expose a partial Win32 session. Keep the active battlefield intact if
       an in-game load fails. */
    if (!reader.failed && (reader.left < save_format::sessionBytes - slot_rules::sessionHeaderBytes) && !g->session.battle &&
        !g->session.strategicMap && (version == save_format::saveVersion))
    {
        g->session.budget = budget;
        g->session.side = side;
        g->session.flags = flags;
    }

    const uint8_t * tail = take(&reader, save_format::sessionBytes - slot_rules::sessionHeaderBytes);

    const unsigned shared = dword(&reader);

    if ((tail == nullptr) || (version != save_format::saveVersion) || (shared > 1U) || reader.failed ||
        (((flags == 0) || (flags == slot_rules::reinforced)) && (battleHint != 0U)) ||
        (((flags == 4) || (flags == slot_rules::reinforcedSave) || (flags == slot_rules::defenseSave) ||
          (flags == slot_rules::reinforcedDefenseSave)) &&
         (battleHint != 1)))
    {
        return nullptr;
    }

    /* Stage everything, including sprite pages and controls. Only publish
       after validation, before linking timers to their permanent owners. */
    std::unique_ptr<Game> staged{new (std::nothrow) Game{}};
    Game * next = staged.get();

    if (next == nullptr)
    {
        return nullptr;
    }

    next->root = g->root;
    next->shared_turn = static_cast<int>(shared);
    next->font = Asset::borrow(g->font.asFile());
    next->x = g->x;
    next->y = g->y;
    next->pointer_moved = g->pointer_moved;
    static_cast<Catalog &>(next->catalog) = g->catalog.asCatalog();
    next->extra_clock_env = g->extra_clock_env;
    next->nextUnitId = g->nextUnitId;
    next->rng = g->rng;

    /* A save preflight owns a disposable generator. Its construction
       draws are not part of the running session's event stream. */
    if (validating)
    {
        next->rng.observe = nullptr;
    }

    next->session.region_file = Asset::borrow(file);
    next->session.saved_session =
        Reader{.p = tail, .left = save_format::sessionBytes - slot_rules::sessionHeaderBytes, .failed = false};
    next->session.budget = budget;
    next->session.side = side;
    next->session.flags = flags;
    next->session.resumed_loop = g->session.battle && g->session.restored;
    next->session.show_hint =
        !g->session.battle && (binary::masked(flags, 2U) != 0) && ((g->session.region_count != 0) || (g->nextUnitId != 0U));
    /* Unlike the campaign, Quick Battle has no difficulty field. */
    next->session.difficulty = g->session.difficulty;

    if (readCampaign(next, &reader, scenario))
    {
        return staged;
    }

    next->session.region_file = {};
    endTraining(next);
    return nullptr;
}

} // namespace

bool reserve::storeCompany(Session & session, int slot)
{
    if (session.reserves.records.size() >= game_limits::reserveEntries)
    {
        return false;
    }

    constexpr size_t capacity = (2 * record_size::titleBytes) + reg::companyBytes + (4 * reg::detachmentBytes);
    Writer writer{capacity};
    auto & force = session.forces.at(session.force_index);
    force.cards = session.local;
    force.company = session.detachmentCompany.front();
    force.slots = session.localDetachmentSlot;
    writeCompanies(&writer, &session, 0, &force, &session.roster.front(), false, true, binary::bit(slot));

    if (writer.failed)
    {
        return false;
    }

    const File data = writer.contents();
    auto & company = session.reserves.records.emplace_back();
    company.bytes.assign_range(data.contents());
    company.header = company.bytes.front() + 2U + company.bytes.at(company.bytes.front() + 1U);
    company.bytes.at(company.header + reg::companyBytes - 1) = session.roster.front().region;
    return true;
}

bool loadSlot(Game * game, int slot)
{
    std::array<char, slot_rules::pathBytes> path{};
    text::write(path, "%d.dat", slot);
    Asset file;

    if ((game->saves == nullptr) || !readAsset(game->saves, path.data(), &file))
    {
        return false;
    }

    auto next = stageSlot(game, file.asFile(), false);

    if (!next)
    {
        file = {};
        return false;
    }

    endTraining(game);
    next->session.region_file = std::move(file);
    game->session = std::move(next->session);
    game->shared_turn = next->shared_turn;

    if (game->session.battle && (game->session.battle->priorSelection >= 0))
    {
        game->session.battle->sortie = &game->session.units.at(game->session.selected);
    }

    if (game->session.strategicMap)
    {
        game->session.roster.front().budget = game->editor_points;
    }

    game->rng = next->rng;
    game->nextUnitId += game->session.count;

    if (game->session.strategicMap)
    {
        game->screen = Screen::StrategicMap;
    }
    else
    {
        enterBattle(game);
    }

    return true;
}

namespace
{

void checkStrategicSave(const Session * session, bool & regional)
{
    if (((session->flags & ~match_flag::tacticalSave) == 0) && (session->force_count == 1) && (session->stage == 0U) &&
        (session->scenes_seen == 3) && (session->difficulty == slot_rules::campaignDifficulty) &&
        (session->companies.front() > 0))
    {
        regional = true;
    }

    if ((session->stage == save_format::targetStage) && (session->owner == 1) &&
        ((((session->flags & ~match_flag::tacticalSave) == slot_rules::reinforcedDefense) && (session->enemy_region == 0)) ||
         (((session->flags & ~match_flag::tacticalSave) == static_cast<int>(match_flag::defense)) &&
          (session->enemy_region == slot_rules::frontier) && (session->force_count == 3) && (session->force_index == 1))) &&
        (session->scenario == slot_rules::defenseScenario) && (session->difficulty == slot_rules::campaignDifficulty) &&
        (battleRegion(session)->mobile.p != nullptr))
    {
        regional = true;
    }

    if (((session->flags & ~match_flag::tacticalSave) == 0) && (session->difficulty == slot_rules::campaignDifficulty) &&
        (session->stage >= 1) && (session->stage <= slot_rules::lastOffensiveStage) &&
        (session->force_count == (session->stage >= slot_rules::firstReinforcement ? 3 : 2)) &&
        (session->forces.at(session->force_index).actions == 0) && (battleRegion(session)->retained_count == 1))
    {
        regional = true;
    }
}

bool checkTacticalSave(int slot, const Session * session, bool & regional)
{
    if (((session->flags & ~match_flag::tacticalSave) == 0) && (session->force_count == 3) && (session->force_index == 1) &&
        (session->enemy_region == board::fortress) &&
        (((session->stage == save_format::targetStage) && (session->regions.at(board::fortress).mobile.p != nullptr)) ||
         ((session->stage == slot_rules::defenseStage) && (session->regions.at(board::fortress).mobile.p == nullptr))) &&
        (session->difficulty == slot_rules::campaignDifficulty))
    {
        regional = true;
    }

    if (!session->battle || (session->battle->recorded_count != session->battle->fallen_count) || (session->round < 1) ||
        (session->round >
         combatRoundLimit(session, regional && (slot == 0)) +
             static_cast<int>((regional || ((session->flags & match_flag::opening) != 0)) && (session->review != 0))) ||
        (session->battle->shot_count != 0) ||
        ((session->battle->blast_count != 0) && ((session->review == 0) || (slot != 0))) ||
        (session->battle->push_count != 0) ||
        ((session->battle->pending != 0) && ((slot != 0) || ((session->battle->pending != field_action::handover) &&
                                                             (session->battle->pending != field_action::withdraw) &&
                                                             (session->battle->pending != field_action::turnEffects)))) ||
        (!regional && ((session->flags & ~match_flag::tacticalSave) != slot_rules::tutorialFlag) &&
         ((session->flags & ~match_flag::tacticalSave) != 2) &&
         (((session->flags & ~match_flag::tacticalSave) != 1) || (session->difficulty != slot_rules::campaignDifficulty) ||
          (session->enemy_region != 0))) ||
        (slot < 0))
    {
        return false;
    }

    if (((session->flags & match_flag::quickBattle) != 0) && (slot != 0) &&
        (((session->side != faction_id::imperial) && (session->side != faction_id::ork)) ||
         (session->faction.front() + session->faction.at(1) != slot_rules::factionSum) ||
         (!session->hotseat && (session->enemy_budget > slot_rules::computerBudget))))
    {
        return false;
    }

    return true;
}

bool checkSaveUnit(int slot, const Session * session, bool regional, const Unit * unit, int kind)
{
    if ((kind == slot_rules::aircraft) && ((session->flags & match_flag::quickBattle) != 0))
    {
        const bool parked = (unit->flags & unit_flag::destroyed) != 0U;
        return ((unit->unitType->flags & unit_type_flag::strikeCraft) != 0U) && ((unit->flags & slot_rules::parked) != 0U) &&
               (parked ? ((unit->position.x == 0) && (unit->position.y == -2)) : session->battle->sortie == unit);
    }

    if ((squadSize(unit->unitType) == 1) && (kind != 2) && (kind != 4) && (kind != slot_rules::launcherKind) &&
        (kind != slot_rules::heavyVehicle) && (kind != slot_rules::titan) &&
        ((kind != slot_rules::aircraft) ||
         (((session->flags & match_flag::opening) == 0) && (!regional || ((unit->flags & slot_rules::parked) == 0U) ||
                                                            ((slot != 0) && ((unit->flags & unit_flag::destroyed) == 0U))))))
    {
        return false;
    }

    if ((kind == slot_rules::titan) && !validMounts(unit))
    {
        return false;
    }

    if ((unit->unitType->key == slot_rules::variableMount) && (unit->replacement == nullptr))
    {
        return false;
    }

    return true;
}

bool canSaveBattle(const Game * game, int slot)
{
    const Session * session = &game->session;
    bool regional = ((session->flags & ~match_flag::tacticalSave) == slot_rules::reinforced) && (session->enemy_region == 1) &&
                    (session->stage <= 1) && (session->difficulty == slot_rules::campaignDifficulty) &&
                    (session->companies.front() > 0) && (strcmp(battleRegion(session)->map.data(), "STARPORT.MPP") == 0);

    checkStrategicSave(session, regional);

    if (!checkTacticalSave(slot, session, regional))
    {
        return false;
    }

    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);
        /* Do not replace a valid slot with a truncated specialist record while the unit extension
           cannot be read. */
        const int kind = unit_type_flag::kind(unit->unitType->flags);

        if (unit->detached)
        {
            if (!session->battle->no_selection && (i == session->selected))
            {
                return false;
            }

            continue;
        }

        if (!checkSaveUnit(slot, session, regional, unit, kind))
        {
            return false;
        }

        /* Long vehicle recoil SETs can outlast combat. Handover saves
           the firing bank, but restoration resumes the idle facing. */
        /* A delayed turn can retain the last run across handover.
           No movement callback is live at this point. */
        const bool paused = regional && (unit->route.turning || session->restored) && retainedLeg(session, unit);

        if ((unit->transfer_action != 0) || unit->route.active || ((unit->route.count != 0) && !paused) ||
            ((unit->recoil != 0) && (unit->recoil != slot_rules::primaryRecoil) &&
             (unit->recoil != slot_rules::secondaryRecoil) &&
             (!regional || (slot != 0) || (unit->recoil != slot_rules::contact) || (session->battle->combatant.at(1) != i))) ||
            ((unit->recoil != 0) && (kind != slot_rules::titan) &&
             ((kind == 1) || (!regional && (((session->flags & match_flag::opening) == 0) || (unit->side != 0))))))
        {
            return false;
        }
    }

    return true;
}

} // namespace

namespace
{

void writeSlot(Game * game, const char * title, int slot, const Session * session, Writer & writer)
{
    if (session->battle && (slot == 0))
    {
        /* Copy all 24 bytes, including the adjacent path and NewPlayer resource name after the
           terminator. */
        static constexpr auto autosave = std::to_array("AUTOSAVE\0sav\\0.dat\0NewPlayer");
        append(&writer, autosave.data(), record_size::titleBytes);
    }
    else
    {
        append(&writer, title, strlen(title));
        append(&writer, nullptr, record_size::titleBytes - strlen(title));
    }

    put32(&writer, save_format::saveVersion);
    put32(&writer, static_cast<uint32_t>(session->battle != nullptr));
    writeSession(&writer, game);

    if (session->battle)
    {
        writeBattle(&writer, session);
    }

    /* A friendly move can separate the regiment from its last
       battlefield. Use the actual loader on the complete stream
       before replacing a slot, including action and roster checks.
       Tactical handovers also need selection and pose validation. */
    const bool checkBattle =
        session->battle &&
        (session->hotseat ||
         ((session->force_count != 0) && (((session->flags & match_flag::defense) != 0) || ((session->flags & 16U) == 0))));

    if (!writer.failed && (slot != 0) && (checkBattle || session->strategicMap))
    {
        auto check = stageSlot(game, writer.contents(), true);

        if (!check)
        {
            writer.failed = true;
        }
        else
        {
            check->session.region_file = {};
            endTraining(check.get());
        }
    }
}

} // namespace

bool saveSlot(Game * game, int slot, const char * title)
{
    const Session * session = &game->session;

    if (((*title) == 0) || (strlen(title) >= record_size::titleBytes) || (game->saves == nullptr) || (slot < 0))
    {
        return false;
    }

    if (session->strategicMap)
    {
        if ((slot == 0) || session->battle || (session->force_count == 0) ||
            (session->difficulty != slot_rules::campaignDifficulty))
        {
            return false;
        }
    }
    else if (!canSaveBattle(game, slot))
    {
        return false;
    }

    SaveFile file;

    for (int attempt = 0; attempt < slot_rules::temporaryAttempts; attempt++)
    {
        const int number = drawAt(&game->rng, "temporary_save:1");

        if (file.create(game->saves, number))
        {
            /* The region slices cannot exceed their source. Include room

               for the fixed tutorial roster and all tactical records. */
            constexpr size_t fixedBudget = 32768;
            constexpr size_t structureBudget = 34;
            constexpr size_t unitBudget = 152;
            Writer writer{session->region_file.size + fixedBudget + (structureBudget * session->map.structures) +
                          (unitBudget * session->count)};

            writeSlot(game, title, slot, session, writer);

            return !writer.failed && file.commit(slot, writer.contents());
        }

        if (errno != EEXIST)
        {
            break;
        }
    }

    return false;
}
