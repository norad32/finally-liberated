#include "fl/campaign/strategic_map.hpp"
#include "fl/battle.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace strategic_map_rules
{

constexpr int maskSignature = 0x0801050a;
constexpr int paletteBytes = 53;
constexpr int headerPadding = 60;
constexpr int packedRun = 192;
constexpr unsigned lengthMask = 63U;
constexpr int firstRegionColor = 16;
constexpr unsigned colorMask = 0x7fffU;
constexpr unsigned opaqueMask = 0xffdfU;
constexpr int regionLimit = 36;
constexpr int imperialStart = 11000;
constexpr int imperialEnd = 12000;
constexpr int orkStart = 13000;
constexpr int orkEnd = 14000;
constexpr int regimentLabel = 0x401;
constexpr int minimumNames = 5;
constexpr int leaderLabel = 0x404;
constexpr int startingDetachments = 7;
constexpr int reinforced = 16;
constexpr int previousForce = 100;
constexpr int nextForce = 101;
constexpr int singleForce = 2200;
constexpr int iconWidth = 20;
constexpr int iconOverlap = 10;
constexpr int companyTop = 455;
constexpr int companyBottom = 475;
constexpr int companyLeft = 57;
constexpr int companyPitch = 99;
constexpr int companyWidth = 84;
constexpr int firstCompany = 200;
constexpr int buttonCount = 9;
constexpr int mapControl = 114;
constexpr int pathBytes = 40;
constexpr int leaveMessage = 10007;
constexpr int friendlyMessage = 1013;
constexpr int dialogHeaderBytes = 10;
constexpr int dialogEntries = 15;
constexpr int spentStatus = 126;
constexpr int readyStatus = 127;
constexpr int turnMessage = 128;
constexpr int forceLimit = 16;
constexpr int articleBottom = 54;
constexpr int lineHeight = 12;
constexpr int articleLeft = 10;
constexpr int articleRight = 550;
constexpr int articleInset = 6;
constexpr int articleWidth = 544;
constexpr int articleHeight = 48;
constexpr int firstBaseline = 14;
constexpr int defaultIcon = 7;
constexpr int rewardTint = 0xc0;
constexpr int captionLeft = 8;
constexpr int captionTop = 63;
constexpr int captionWidth = 542;
constexpr int statusLeft = 50;
constexpr int statusTop = 437;
constexpr int statusWidth = 393;
constexpr int statusHeight = 15;
constexpr int statusBaseline = 441;
constexpr int actionLeft = 177;
constexpr int regionLeft = 247;
constexpr int countCenter = 25;
constexpr int countY = 459;
constexpr int selectedTint = 0x6000;
constexpr int normalTint = 0x1800;
constexpr int enemyTint = 0x300;
constexpr int nameBytes = 32;
constexpr int labelBytes = 48;
constexpr int formatBytes = 84;
constexpr int defaultScenario = 800;
constexpr int eastScenario = 808;
constexpr int eastOrder = 0x2200;
constexpr int westScenario = 809;
constexpr int westOrder = 0x2100;
constexpr int southScenario = 810;
constexpr int southOrder = 0x2400;
constexpr int northScenario = 811;
constexpr int northOrder = 0x2300;
constexpr int orderStep = 0x100;
constexpr int attack = 0x10;
constexpr int stacked = 0x82;
constexpr int siegeStage = 9;
constexpr int reserveRegion = 37;
constexpr int guard = 0x30;
constexpr unsigned guardBit = 0x20U;
constexpr int firstSceneStage = 8;
constexpr int lastSceneStage = 12;
constexpr int reserveMessage = 116;
constexpr int save = 2105;
constexpr int options = 2106;
constexpr int load = 2098;
constexpr int quit = 102;
constexpr int zoomIn = 1030;
constexpr int zoomOut = 1040;
constexpr int codexButton = 2200;
constexpr int attackMessage = 125;
constexpr int pastCompanies = 204;
constexpr int middleWidth = 933;
constexpr int middleHeight = 531;
constexpr int tabKey = 9;

} // namespace strategic_map_rules

namespace strategic_map_layout
{

constexpr int mapWidth = 1226;
constexpr int mapHeight = 714;
constexpr int pixels = mapWidth * mapHeight;
constexpr int top = 83;
constexpr int viewHeight = 348;

} // namespace strategic_map_layout

/* A newly awarded garrison has a template region byte. Its caller
   supplies the new location; imported player records are checked on load. */
bool readForce(CampaignForce * force, Reader * reader, const Catalog * catalog)
{
    Regiment army = {};
    const auto header = reader->remaining();
    const uint8_t * start = header.data();

    // Removing a company leaves the editor cursor on its vacant slot.
    if (!readRegiment(reader, &army, catalog) || (army.detachmentCount == 0) ||
        (storage::at(header, regiment_field::cursor) >= 4) || (storage::at(header, regiment_field::actions) > 1) ||
        (memchr(start, 0, record_size::titleBytes) == nullptr))
    {
        return false;
    }

    *force = CampaignForce{
        .source = {.p = start, .left = static_cast<size_t>(reader->p - start), .failed = false},
        .actions = storage::at(header, regiment_field::actions),
        .companies = army.companies,
    };
    memcpy(force->name.data(), start, sizeof force->name);
    memcpy(force->labels.data(), army.labels.data(), sizeof force->labels);
    PlayerRoster * roster = &force->roster;
    roster->region = storage::at(header, regiment_field::region);
    roster->current_company = storage::at(header, regiment_field::cursor);
    roster->mask = storage::at(header, regiment_field::presence);

    for (int slot = 0; slot < 4; slot++)
    {
        if ((roster->mask & binary::bit(slot)) == 0U)
        {
            continue;
        }

        const auto record = header.subspan(army.companyOffset.at(slot));
        auto & original = force->originals.at(slot);
        original.header = record.front() + 2U + storage::at(record, record.front() + 1U);
        const auto prefix = record.first(original.header + regiment_field::companyBytes);
        original.bytes.assign(prefix.begin(), prefix.end());
    }

    memcpy(roster->current_slot.data(), army.cursor.data(), sizeof army.cursor);
    memcpy(roster->next_serial.data(), army.next_serial.data(), sizeof army.next_serial);
    memcpy(roster->tail.data(), army.tail.data(), sizeof army.tail);
    memcpy(roster->experience.data(), army.experience.data(), sizeof army.experience);
    memcpy(roster->names.data(), army.names.data(), sizeof army.names);
    memcpy(roster->serial.data(), army.serial.data(), sizeof army.serial);
    memcpy(roster->leader.data(), army.leaders.data(), sizeof army.leaders);

    for (int i = 0; i < army.detachmentCount; i++)
    {
        const DetachmentCard * card = findDetachmentCard(catalog, army.keys.at(i));
        const int company = army.company.at(i);

        if ((card == nullptr) || (army.strength.at(i) == 0U) || (army.experience.at(i) > 2) || (army.cursor.at(company) >= 4) ||
            (army.serial.at(i) == 0U) || (army.serial.at(i) >= army.next_serial.at(company)))
        {
            return false;
        }

        for (int j = 0; j < i; j++)
        {
            if (std::cmp_equal(army.company.at(j), company) && (army.serial.at(j) == army.serial.at(i)))
            {
                return false;
            }
        }

        force->cards.at(i) = card;
        force->company.at(i) = army.company.at(i);
        force->slots.at(i) = army.slots.at(i);
        roster->strength.at(i) = army.strength.at(i);
        roster->status.at(i) = storage::at(header, army.slot_offset.at(i) + reserve_field::status);
        roster->understrength.at(i) = storage::at(header, army.slot_offset.at(i) + reserve_field::understrength);
        roster->live.at(i) = army.live.at(i);
    }

    return true;
}

namespace
{

void storeForce(Session * session, int actions)
{
    CampaignForce * force = &session->forces.at(session->force_index);
    force->source = session->saved_army;
    force->actions = actions;
    force->roster = session->roster.front();
    force->companies = session->companies.front();
    memcpy(force->name.data(), session->regiment.data(), sizeof force->name);
    memcpy(force->labels.data(), session->report.labels.data(), sizeof force->labels);
    force->cards = session->local;
    memcpy(force->company.data(), session->detachmentCompany.front().data(), sizeof force->company);
    memcpy(force->slots.data(), session->localDetachmentSlot.data(), sizeof force->slots);
}

} // namespace

void moveCard(Session * session, int dest, int src)
{
    PlayerRoster * army = session->roster.data();
    session->local.at(dest) = session->local.at(src);
    session->detachmentCompany.front().at(dest) = session->detachmentCompany.front().at(src);
    session->localDetachmentSlot.at(dest) = session->localDetachmentSlot.at(src);
    army->status.at(dest) = army->status.at(src);
    army->experience.at(dest) = army->experience.at(src);
    army->serial.at(dest) = army->serial.at(src);
    army->strength.at(dest) = army->strength.at(src);
    army->understrength.at(dest) = army->understrength.at(src);
    army->live.at(dest) = army->live.at(src);
    army->tail.at(dest) = army->tail.at(src);
    memcpy(army->names.at(dest).data(), army->names.at(src).data(), sizeof army->names.at(dest));
}

/* Wait until the report has consumed the tactical indices. Select the vacated slot without
   renumbering surviving detachments. */
void finishForce(Session * session)
{
    CampaignForce * force = &session->forces.at(session->force_index);
    PlayerRoster * army = &session->roster.at(session->owner);
    int count = 0;

    for (int i = 0; (i < board::detachmentSlots) && (force->cards.at(i) != nullptr); i++)
    {
        army->experience.at(i) = session->report.rank.at(i);

        if (session->owner != 0)
        {
            continue;
        }

        if (army->strength.at(i) == 0U)
        {
            army->current_slot.at(force->company.at(i)) = force->slots.at(i) - 1;
            continue;
        }

        if (i != count)
        {
            moveCard(session, count, i);
        }

        count++;
    }

    if (session->owner != 0)
    {
        force->roster = *army;
    }
    else
    {
        for (int i = count; i < board::detachmentSlots; i++)
        {
            session->local.at(i) = nullptr;
        }

        storeForce(session, force->actions);
    }
}

void selectForce(Session * session, int index)
{
    const CampaignForce * force = &session->forces.at(index);
    session->force_index = index;
    session->saved_army = force->source;
    const int balance = session->roster.front().budget;
    session->roster.front() = force->roster;
    session->roster.front().budget = balance;
    session->companies.front() = force->companies;

    if (session->strategicMap)
    {
        session->strategicMap->actions = force->actions;
    }

    memcpy(session->regiment.data(), force->name.data(), sizeof force->name);
    memcpy(session->report.labels.data(), force->labels.data(), sizeof force->labels);
    session->local = force->cards;
    memcpy(session->detachmentCompany.front().data(), force->company.data(), sizeof force->company);
    memcpy(session->localDetachmentSlot.data(), force->slots.data(), sizeof force->slots);
}

/* PCX packets can continue onto the next row. NEWMAP3 has one byte per pixel and no
   scanline padding. */
namespace
{

bool decodeMask(StrategicMap * strategicMap, File pcx)
{
    Reader reader = {.p = pcx.bytes, .left = pcx.size, .failed = false};

    const auto signature = dword(&reader);

    if ((signature != strategic_map_rules::maskSignature) || (dword(&reader) != 0))
    {
        return false;
    }

    const int lastColumn = word(&reader);

    if ((lastColumn != strategic_map_layout::mapWidth - 1) || (word(&reader) != strategic_map_layout::mapHeight - 1) ||
        (take(&reader, strategic_map_rules::paletteBytes) == nullptr) || (byte(&reader) != 1) ||
        (word(&reader) != strategic_map_layout::mapWidth) || (take(&reader, strategic_map_rules::headerPadding) == nullptr))
    {
        return false;
    }

    for (int i = 0; i < strategic_map_layout::pixels;)
    {
        int v = byte(&reader);
        int count = 1;

        if (v >= strategic_map_rules::packedRun)
        {
            count = binary::masked(v, strategic_map_rules::lengthMask);
            v = byte(&reader);
        }

        if (reader.failed || (count == 0) || (count > strategic_map_layout::pixels - i))
        {
            return false;
        }

        std::fill_n(&strategicMap->mask.at(i), count, v);
        i += count;
    }

    return true;
}

/* Skip one pixel after each region run. Keep the lists in region order: unaligned tint
   pairs can read the preceding region. */
bool indexRuns(StrategicMap * strategicMap)
{
    std::array<int *, map_limits::regionCount> tail{};

    for (int i = 0; i < map_limits::regionCount; i++)
    {
        tail.at(i) = &strategicMap->first.at(i);
    }

    int count = 0;

    for (int i = 0; i < strategic_map_layout::pixels; i++)
    {
        if ((static_cast<unsigned>(strategicMap->mask.at(i) - strategic_map_rules::firstRegionColor) <
             map_limits::regionCount) &&
            ((i == 0) || (strategicMap->mask.at(i) != strategicMap->mask.at(i - 1))))
        {
            count++;
        }
    }

    strategicMap->runs.allocate(count + 1);

    if (!strategicMap->runs)
    {
        return false;
    }

    int index = 0;

    for (int i = 0; i < strategic_map_layout::pixels; i++)
    {
        const int region = strategicMap->mask.at(i) - 16;

        if (static_cast<unsigned>(region) >= map_limits::regionCount)
        {
            continue;
        }

        MaskRun * run = &strategicMap->runs.at(++index);
        *tail.at(region) = index;
        tail.at(region) = &run->next;
        run->start = i;

        while ((i < strategic_map_layout::pixels) &&
               (strategicMap->mask.at(i) == region + strategic_map_rules::firstRegionColor))
        {
            i++;
        }

        run->end = i;
    }

    strategicMap->run_count = index;
    return true;
}

void shadeRegion(Session * session, StrategicMap * strategicMap, int pass, int region)
{
    for (int k = strategicMap->first.at(region); k != 0; k = strategicMap->runs.at(k).next)
    {
        int i = strategicMap->runs.at(k).start;
        int end = strategicMap->runs.at(k).end;

        if (pass == 0)
        {
            for (; i < end; i++)
            {
                strategicMap->work.at(i) = palette::half(strategicMap->work.at(i));
            }

            continue;
        }

        /* An unaligned first pair advances two pixels but consumes only one word of the run
           length. */
        const int tint = (session->regions.at(region).enemy.companies != 0U) ? 0xa208 : 0xc108;

        if (binary::parity(i) != 0)
        {
            strategicMap->work.at(i + 1) =
                composite(tint, binary::masked(strategicMap->work.at(i), strategic_map_rules::colorMask));
            strategicMap->work.at(i) = strategicMap->work.at(i - 1);
            i += 2;
            end++;
        }

        for (; i < end; i++)
        {
            strategicMap->work.at(i) = composite(tint, strategicMap->work.at(i));
        }

        if (binary::parity(strategicMap->runs.at(k).end) != 0)
        {
            strategicMap->work.at(end) &= strategic_map_rules::opaqueMask;
        }
    }
}

void shade(Session * session)
{
    StrategicMap * strategicMap = session->strategicMap.get();
    std::array<bool, map_limits::regionCount> adjacent = {};
    const Region * home = &session->regions.at(session->roster.front().region);

    for (int j = 0; j < board::directions; j++)
    {
        if (static_cast<unsigned>(home->neighbors.at(j)) < map_limits::regionCount)
        {
            adjacent.at(static_cast<int>(home->neighbors.at(j))) = true;
        }
    }

    std::copy_n(strategicMap->base.pixels, strategic_map_layout::pixels, strategicMap->work.data());

    for (int pass = 0; pass <= static_cast<int>(strategicMap->tint); pass++)
    {
        for (int region = 0; region < ((pass != 0) ? strategic_map_rules::regionLimit : map_limits::regionCount); region++)
        {
            if ((pass == 0) && !adjacent.at(region))
            {
                continue;
            }

            shadeRegion(session, strategicMap, pass, region);
        }
    }
}

void clearCompanies(Regiment * army)
{
    Regiment empty = {};
    memcpy(empty.strips.data(), army->strips.data(), sizeof empty.strips);
    *army = empty;
}

} // namespace

/* Leave the defeated static regiment and its deployment grid in the region. A whole
   garrison becomes another player regiment. */
bool settleRegion(Game * game)
{
    Session * session = &game->session;
    Region * home = &session->regions.at(session->enemy_region);

    if (home->mobile.p != nullptr)
    {
        Reader resident = home->retained;
        Regiment army = {};

        if (!readRegiment(&resident, &army, &game->catalog) || (resident.left != 0U))
        {
            return false;
        }

        /* The backing stream predates any conquest in this process. */
        if (home->resident_defeated)
        {
            clearCompanies(&army);
        }

        home->enemy = army;
        home->mobile = Reader{};
        home->mobileCardKey = 0;
        home->mobile_kind = 0;
        home->retained_count = 1;

        if ((army.companies != 0U) || ((session->flags & match_flag::defense) != 0))
        {
            return true;
        }
    }

    if ((home->retained.left < regiment_field::bytes) || (home->retained_count != 1))
    {
        return false;
    }

    if (home->garrison.p != nullptr)
    {
        Reader source = home->garrison;

        if ((storage::at(source.remaining(), regiment_field::actions) >= 2) || (session->awarded_army.p != nullptr) ||
            !readRegiment(&source, &session->report.reward, &game->catalog) || (source.left != 0U))
        {
            return false;
        }

        session->awarded_army = home->garrison;
    }

    session->roster.front().region = session->enemy_region;
    session->scenes_requested |= home->scenes;
    /* Capturing removes the companies, not the local deployment strips.
       A later counterattack uses them even without a strategic map reload. */
    home->resident_defeated = true;
    clearCompanies(&home->enemy);

    for (unsigned i = 0; i < home->reward_count; i++)
    {
        const unsigned key = home->rewards.at(i);

        if ((key >= strategic_map_rules::imperialStart) && (key < strategic_map_rules::imperialEnd))
        {
            session->unlocks.at(key - strategic_map_rules::imperialStart) = 1;
        }
        else if ((key >= strategic_map_rules::orkStart) && (key < strategic_map_rules::orkEnd))
        {
            session->unlocks.at(key - strategic_map_rules::imperialEnd) = 1;
        }
        else
        {
            return false;
        }
    }

    return true;
}

/* The opening force is replaced, not augmented. */
namespace
{

bool assembleReinforcements(Game * game, Session * session)
{
    const Reader names = resource(session->strategicMap->strings.asFile(), "PreGenStr");
    memset(session->regiment.data(), 0, sizeof session->regiment);

    if (!message(names, strategic_map_rules::regimentLabel, session->regiment.data(), sizeof session->regiment))
    {
        return false;
    }

    Asset file;

    if (!readAsset(game->root, "dat/cmpldr.dat", &file))
    {
        return false;
    }

    Reader leaders = {.p = file.bytes, .left = file.size, .failed = false};
    unsigned count = dword(&leaders);
    PlayerRoster replacement = {.mask = 3, .current_company = 1};
    PlayerRoster * army = &replacement;
    bool ok = (count >= strategic_map_rules::minimumNames) && (count * record_size::companyLeaderBytes == leaders.left);

    for (int i = 0; ok && (i < 2); i++)
    {
        memcpy(army->leader.at(i).data(),
               std::span{leaders.p, leaders.left}.subspan(record_size::companyLeaderBytes * 4 * i).data(),
               map_limits::leaderBytes);
        auto & label = session->report.labels.at(i);
        label.front().front() = static_cast<char>('1' + i);
        label.front().at(1) = 0;
        ok = message(names, strategic_map_rules::leaderLabel + (3 * i), label.at(1).data(), record_size::titleBytes);
    }

    file = {};

    if (!ok || !readAsset(game->root, "dat/dtchldr.dat", &file))
    {
        return false;
    }

    Reader pool = {.p = file.bytes, .left = file.size, .failed = false};
    count = dword(&pool);
    storage::Buffer<uint8_t> used;

    if ((count != 0U) && (count * record_size::detachmentLeaderBytes == pool.left))
    {
        used.allocate(count);
    }

    ok = static_cast<bool>(used);

    /* Leader claims last for the life of the process. Saves restore detachment names but not
       the claim bits. */
    if (ok && !session->restored)
    {
        for (size_t j = 0; j < count; j++)
        {
            for (int i = 0; i < 4; i++)
            {
                if (strncmp(
                        text::field<record_size::titleBytes>(
                            std::span{pool.p, pool.left}.subspan((record_size::detachmentLeaderBytes * j) + sizeof(uint32_t)))
                            .data(),
                        session->roster.front().names.at(i).data(),
                        record_size::titleBytes) == 0)
                {
                    used.at(j) = 1;
                }
            }
        }
    }

    static constexpr std::array<int, 7> keys = {{0x2b5c, 0x2b78, 0x2b9b, 0x2b64, 0x2b98, 0x2b60, 0x2b64}};
    session->local.fill(nullptr);

    for (int i = 0; ok && (i < strategic_map_rules::startingDetachments); i++)
    {
        const DetachmentCard * card = findDetachmentCard(&game->catalog, keys.at(i));
        ok = (card != nullptr) && (card->count != 0);

        if (!ok)
        {
            break;
        }

        session->local.at(i) = card;
        army->experience.at(i) = card->experience;
        army->strength.at(i) = card->count;
        army->live.at(i) = regiment_field::liveUnits(card->count);
        session->detachmentCompany.front().at(i) = i / 4;
        army->current_slot.at(i / 4) = i % 4;
        army->next_serial.at(i / 4) = (i % 4) + 2;
        session->localDetachmentSlot.at(i) = army->serial.at(i) = (i % 4) + 1;
        const auto name = chooseName(&game->rng, pool, used, card->type_mask);
        text::write(army->names.at(i), "%s", name.data());
    }

    file = {};
    session->roster.front() = replacement;
    session->companies.front() = 2;
    session->flags = strategic_map_rules::reinforced;
    session->scenes_seen |= 1U;
    session->saved_army = Reader{};
    return ok;
}

bool reinforcements(Game * game)
{
    Session * session = &game->session;

    if (!settleRegion(game))
    {
        return false;
    }

    return assembleReinforcements(game, session);
}

int firstControl(const Session * session)
{
    if ((session->force_index != 0) || session->strategicMap->back_enabled)
    {
        return strategic_map_rules::previousForce;
    }

    return session->force_count > 1 ? strategic_map_rules::nextForce : strategic_map_rules::singleForce;
}

/* Each marker overlaps the left half of its predecessor. Hit testing excludes the edges
   and uses unscaled map coordinates. */
int hitMarker(const Session * session, int region, int x, int y)
{
    const Region * r = &session->regions.at(region);

    if ((y <= r->y) || (y >= r->y + strategic_map_rules::iconWidth))
    {
        return -1;
    }

    int left = r->x;
    int last = -1;

    for (int j = 0; j < session->force_count; j++)
    {
        const int i = session->strategicMap->marker_order.at(j);

        if (std::cmp_not_equal(session->forces.at(i).roster.region, region))
        {
            continue;
        }

        if ((x > left + strategic_map_rules::iconOverlap) && (x < left + strategic_map_rules::iconWidth))
        {
            return i;
        }

        last = i;
        left -= strategic_map_rules::iconOverlap;
    }

    return (x > left + strategic_map_rules::iconOverlap) && (x <= left + strategic_map_rules::iconWidth) ? last : -1;
}

int controlAt(const StrategicMap * strategicMap, int x, int y)
{
    /* The four company panels are type-1 controls, drawn as icon runs. */
    if ((y >= strategic_map_rules::companyTop) && (y < strategic_map_rules::companyBottom) &&
        (x >= strategic_map_rules::companyLeft) &&
        (x < strategic_map_rules::companyLeft + (4 * strategic_map_rules::companyPitch)) &&
        ((x - strategic_map_rules::companyLeft) % strategic_map_rules::companyPitch < strategic_map_rules::companyWidth))
    {
        return strategic_map_rules::firstCompany + ((x - strategic_map_rules::companyLeft) / strategic_map_rules::companyPitch);
    }

    for (int i = 0; i < strategic_map_rules::buttonCount; i++)
    {
        const Rect rect = strategicMap->controls.at(i).rect;

        if ((x >= rect.x) && (x < rect.x + rect.w) && (y >= rect.y) && (y < rect.y + rect.h))
        {
            return strategicMap->controls.at(i).command;
        }
    }

    return (y >= strategic_map_layout::top) && (y < strategic_map_layout::top + strategic_map_layout::viewHeight)
               ? strategic_map_rules::mapControl
               : 0;
}

/* Reopen the briefing on a new turn. Cycling regiments refreshes only the map. */
void loadBriefing(Game * game)
{
    Session * session = &game->session;
    StrategicMap * strategicMap = session->strategicMap.get();
    const Region * home = &session->regions.at(session->roster.front().region);
    text::write(strategicMap->heading,
                "%s          ~Resources: %d    (%s Controlled)",
                home->label.data(),
                home->income,
                strategicMap->friendly.data());
    strategicMap->article = {};

    if ((strpbrk(home->text.data(), "/\\:") == nullptr) && (strstr(home->text.data(), "..") == nullptr))
    {
        std::array<char, strategic_map_rules::pathBytes> path{};
        text::write(path, "txt/%s", home->text.data());
        readAsset(game->root, path.data(), &strategicMap->article);
    }

    strategicMap->briefing = false;
}

} // namespace

namespace
{

bool loadStrategicMapResources(Game * game, bool reinforce, Session * session)
{
    session->strategicMap.reset(new (std::nothrow) StrategicMap{});
    StrategicMap * strategicMap = session->strategicMap.get();

    if (strategicMap == nullptr)
    {
        return false;
    }

    strategicMap->width = canvas::width;
    strategicMap->height = strategic_map_layout::viewHeight;
    strategicMap->mask.allocate(strategic_map_layout::pixels);
    strategicMap->work.allocate(strategic_map_layout::pixels + 2);
    Asset file;

    if (!strategicMap->mask || !strategicMap->work || !readAsset(game->root, "pcx/newmap3.pcx", &file))
    {
        return false;
    }

    bool ok = decodeMask(strategicMap, file.asFile());
    file = {};

    if (!ok || !indexRuns(strategicMap) || !imageLoad(game->root, "bin/stratmap.img", &strategicMap->base, false) ||
        (strategicMap->base.width != strategic_map_layout::mapWidth) ||
        (strategicMap->base.height != strategic_map_layout::mapHeight) ||
        !imageLoad(game->root, "tga/mapscrn.tga", &strategicMap->background, true) ||
        !readAsset(game->root, "spmarine.res", &strategicMap->strings) || !readAsset(game->root, "globstr.res", &file))
    {
        return false;
    }

    ok = message(resource(file.asFile(), "Strings"),
                 strategic_map_rules::leaveMessage,
                 strategicMap->leave.data(),
                 sizeof strategicMap->leave) &&
         message(resource(file.asFile(), "Strings"),
                 strategic_map_rules::friendlyMessage,
                 strategicMap->friendly.data(),
                 sizeof strategicMap->friendly);
    file = {};
    Reader dialog = resource(strategicMap->strings.asFile(), "MapScrn");
    const Reader text = resource(strategicMap->strings.asFile(), "StratMapStr");

    if (!ok || (take(&dialog, strategic_map_rules::dialogHeaderBytes) == nullptr) ||
        (word(&dialog) != strategic_map_rules::dialogEntries) ||
        !message(
            text, strategic_map_rules::spentStatus, strategicMap->status.front().data(), sizeof strategicMap->status.front()) ||
        !message(
            text, strategic_map_rules::readyStatus, strategicMap->status.at(1).data(), sizeof strategicMap->status.at(1)) ||
        !message(text, strategic_map_rules::turnMessage, strategicMap->turn.data(), sizeof strategicMap->turn))
    {
        return false;
    }

    for (int i = 0; i < strategic_map_rules::buttonCount; i++)
    {
        if (!readButton(&strategicMap->controls.at(i), game->root, &dialog))
        {
            return false;
        }
    }

    if (reinforce && !reinforcements(game))
    {
        return false;
    }

    if (session->force_count == 0)
    {
        session->force_count = 1;
        storeForce(session, 1);
    }

    if (session->awarded_army.p != nullptr)
    {
        Reader source = session->awarded_army;

        if (session->force_count >= strategic_map_rules::forceLimit)
        {
            return false;
        }

        CampaignForce * reward = &session->forces.at(session->force_count);

        if (!readForce(reward, &source, &game->catalog) || (source.left != 0U))
        {
            return false;
        }

        reward->roster.region = session->roster.front().region;
        reward->actions = 0;
        session->force_count++;
    }

    /* A garrison is added before the attacker moves in. Reloading
       rebuilds the regional lists from the stored reserve table. */
    for (int i = 0; i < session->force_count; i++)
    {
        strategicMap->marker_order.at(i) = (session->awarded_army.p != nullptr) ? session->force_count - i - 1 : i;
    }

    strategicMap->actions = session->forces.at(session->force_index).actions;
    /* Update Back before clamping a removed army's index. That enabled state survives until
       the next selection. */
    strategicMap->back_enabled =
        (session->force_index != 0) || (!session->victory && (session->round != 0) && (session->force_count == 1));

    return true;
}

} // namespace

bool openStrategicMap(Game * game, bool reinforce)
{
    Session * session = &game->session;

    if (!loadStrategicMapResources(game, reinforce, session))
    {
        return false;
    }

    if ((session->small_font.bytes == nullptr) && !readAsset(game->root, "char77.fnt", &session->small_font))
    {
        return false;
    }

    if ((session->wallpaper.pixels == nullptr) && !imageLoad(game->root, "tga/im1.tga", &session->wallpaper, true))
    {
        return false;
    }

    resumeStrategicMap(game);
    return true;
}

void resumeStrategicMap(Game * game)
{
    Session * session = &game->session;
    StrategicMap * strategicMap = session->strategicMap.get();
    loadBriefing(game);
    /* A returning report refreshes the control under the cursor, even when the player used
       only the keyboard since loading. */
    strategicMap->clear_hint = strategicMap->briefing = false;
    strategicMap->hover =
        (game->pointer_moved || (game->screen == Screen::Result)) ? controlAt(strategicMap, game->x, game->y) : 0;
    strategicMap->focus = (strategicMap->hover == strategic_map_rules::mapControl) || (strategicMap->hover == 0)
                              ? firstControl(session)
                              : strategicMap->hover;
    game->pressed = game->focus = 0;
    game->screen = Screen::StrategicMap;
    shade(session);
}

namespace
{

void marker(const Game * game, const Region * region, int icon, int edge, int offset)
{
    StrategicMap * strategicMap = game->session.strategicMap.get();

    if ((region->x < 0) || (region->x >= strategic_map_layout::mapWidth) || (region->y < 0) ||
        (region->y >= strategic_map_layout::mapHeight))
    {
        return;
    }

    const int left = strategicMap->x + ((region->x + offset) * strategicMap->width / strategic_map_layout::mapWidth);
    const int top = strategicMap->y + (region->y * strategicMap->height / strategic_map_layout::mapHeight);
    constexpr int iconSide = 20;
    constexpr size_t iconArea = static_cast<size_t>(iconSide) * iconSide;
    const int w = strategicMap->width * iconSide / strategic_map_layout::mapWidth;
    const int h = strategicMap->height * iconSide / strategic_map_layout::mapHeight;

    if ((icon < 0) || (icon >= game->card_icons.height / iconSide))
    {
        return;
    }

    const auto pixels = game->card_icons.view().subspan(iconArea * icon, iconArea);

    for (int y = 0; y <= h; y++)
    {
        if (static_cast<unsigned>(y + top) >= strategic_map_layout::viewHeight)
        {
            continue;
        }

        for (int x = 0; x < w; x++)
        {
            if (static_cast<unsigned>(x + left) >= canvas::width)
            {
                continue;
            }

            uint16_t * dst = &strategicMap->scaled.at(y + top).at(x + left);

            if ((edge != 0) && ((x == 0) || (y == 0) || (x == w - 1) || (y == h)))
            {
                *dst = color565(edge);
            }
            else if (y < h)
            {
                *dst = storage::at(pixels, ((y * iconSide / h) * iconSide) + (x * iconSide / w));
            }
        }
    }
}

void drawArticle(Game * game, const StrategicMap * strategicMap, int & x, int & y, bool & highlight, int part)
{
    const auto article = std::span{strategicMap->article.bytes, strategicMap->article.size};
    const size_t size = (part != 0) ? strategicMap->article.size : strlen(strategicMap->heading.data());

    for (size_t i = 0; (i < size) && (y < strategic_map_rules::articleBottom); i++)
    {
        const unsigned char ch =
            (part != 0) ? storage::at(article, i) : static_cast<unsigned char>(strategicMap->heading.at(i));

        if (ch == '\r')
        {
            continue;
        }

        if (ch == '\n')
        {
            y += strategic_map_rules::lineHeight;
            x = strategic_map_rules::articleLeft;
            continue;
        }

        if (ch == '~')
        {
            highlight = true;
            continue;
        }

        if (ch == ' ')
        {
            highlight = false;
        }

        if (x < strategic_map_rules::articleRight)
        {
            x += briefLetter(
                &game->surface, game->session.small_font.asFile(), ch, x, y, highlight ? palette::light : palette::white, 0);
        }
    }

    x = strategic_map_rules::articleLeft;
    y += strategic_map_rules::lineHeight;
}

void briefing(Game * game, const StrategicMap * strategicMap)
{
    fill(&game->surface,
         Rect{
             .x = strategic_map_rules::articleInset,
             .y = strategic_map_rules::articleInset,
             .w = strategic_map_rules::articleWidth,
             .h = strategic_map_rules::articleHeight,
         },
         palette::paper);
    int x = strategic_map_rules::articleLeft;
    int y = strategic_map_rules::firstBaseline;
    bool highlight = false;

    for (int part = 0; part < 2; part++)
    {
        drawArticle(game, strategicMap, x, y, highlight, part);
    }
}

} // namespace

namespace
{

void drawRewards(Game * game, const Session * session, int j)
{
    for (int i = 0; i < board::directions; i++)
    {
        const int region = binary::signExtend(session->regions.at(j).neighbors.at(i));

        if (static_cast<unsigned>(region) >= map_limits::regionCount)
        {
            continue;
        }

        const Region * other = &session->regions.at(region);

        if ((other->enemy.detachmentCount == 0) ||
            ((game->screen == Screen::StrategicMapAttack) && (other->mobile.p != nullptr)))
        {
            continue;
        }

        const DetachmentCard * last =
            findDetachmentCard(&game->catalog, other->enemy.keys.at(other->enemy.detachmentCount - 1));

        if (last != nullptr)
        {
            marker(game,
                   other,
                   (last->icons.at(1) != 0U) ? art::iconIndex(last->icons.at(1)) : strategic_map_rules::defaultIcon,
                   strategic_map_rules::rewardTint,
                   0);
        }

        if (other->mobile.p != nullptr)
        {
            last = findDetachmentCard(&game->catalog, other->mobileCardKey);

            if (last != nullptr)
            {
                marker(game,
                       other,
                       (last->icons.at(1) != 0U) ? art::iconIndex(last->icons.at(1)) : strategic_map_rules::defaultIcon,
                       strategic_map_rules::rewardTint,
                       -strategic_map_rules::iconOverlap);
            }
        }
    }
}

void drawStrategicMapControls(Game * game,
                              const Session * session,
                              StrategicMap * a,
                              Surface * out,
                              int selected,
                              const CampaignForce * force,
                              const Region * home)
{
    for (int i = 0; i < strategic_map_rules::buttonCount; i++)
    {
        const Button * button = &a->controls.at(i);
        const bool disabled = ((button->command == 100) && !a->back_enabled) ||
                              ((button->command == 101) && (selected + 1 >= session->force_count));
        const bool focused = (game->screen == Screen::StrategicMap) && (a->focus == button->command);
        const int state = game->pressed == button->command ? 2 : static_cast<int>(focused);
        const int frame = disabled ? 3 : state;
        blit(out, &button->art, frame, button->rect.x, button->rect.y, true);
    }

    std::array<char, game_limits::messageBytes> text{};

    if (a->briefing)
    {
        briefing(game, a);
    }

    if (!a->clear_hint && message(resource(a->strings.asFile(), "StratMapStr"), a->hover, text.data(), sizeof text))
    {
        fill(out,
             Rect{
                 .x = strategic_map_rules::captionLeft,
                 .y = strategic_map_rules::captionTop,
                 .w = strategic_map_rules::captionWidth,
                 .h = art::fontHeight(game->font),
             },
             palette::paper);
        paintText(out,
                  game->font.asFile(),
                  text.data(),
                  strategic_map_rules::captionLeft,
                  strategic_map_rules::captionTop,
                  palette::light);
    }

    fill(out,
         Rect{
             .x = strategic_map_rules::statusLeft,
             .y = strategic_map_rules::statusTop,
             .w = strategic_map_rules::statusWidth,
             .h = strategic_map_rules::statusHeight,
         },
         palette::paper);
    const int ink = (a->actions != 0) ? 0x738e : 0x39c7;
    paintText(out,
              session->small_font.asFile(),
              force->name.data(),
              strategic_map_rules::companyLeft,
              strategic_map_rules::statusBaseline,
              ink);
    paintText(out,
              session->small_font.asFile(),
              a->status.at(static_cast<size_t>(a->actions == 0)).data(),
              strategic_map_rules::actionLeft,
              strategic_map_rules::statusBaseline,
              ink);
    paintText(out,
              session->small_font.asFile(),
              home->label.data(),
              strategic_map_rules::regionLeft,
              strategic_map_rules::statusBaseline,
              ink);
    text::write(text, "%d", game->screen == Screen::StrategicMapAttack ? a->previous_budget : session->budget);
    paintText(out,
              game->font.asFile(),
              text.data(),
              strategic_map_rules::countCenter - (textWidth(game->font.asFile(), text.data()) / 2),
              strategic_map_rules::countY,
              palette::white);
    Image icons = game->unit_icons.asImage();
    icons.frames = icons.height / strategic_map_rules::iconWidth;
    icons.height = strategic_map_rules::iconWidth;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        const int left = 57 + (99 * (i / 4)) + (21 * (i % 4));
        fill(out,
             Rect{
                 .x = left,
                 .y = strategic_map_rules::companyTop,
                 .w = strategic_map_rules::iconWidth,
                 .h = strategic_map_rules::iconWidth,
             },
             palette::paper);
    }

    for (int i = 0; (i < board::detachmentSlots) && (force->cards.at(i) != nullptr); i++)
    {
        const int left = 57 + (99 * force->company.at(i)) + (21 * (force->slots.at(i) - 1));
        blit(out,
             &icons,
             art::iconIndex(force->cards.at(i)->unitTypes.front()->icon),
             left,
             strategic_map_rules::companyTop,
             true);
    }

    if ((game->screen == Screen::StrategicMapExit) || (game->screen == Screen::StrategicMapTurn))
    {
        drawPrompt(game, (game->screen == Screen::StrategicMapExit ? a->leave : a->turn).data());
    }

    if ((game->screen == Screen::StrategicMapAttack) || (game->screen == Screen::StrategicMapOrders) ||
        (game->screen == Screen::StrategicMapSpent))
    {
        drawPrompt(game, session->caption.data());
    }
}

} // namespace

void drawStrategicMap(Game * game)
{
    const Session * session = &game->session;
    StrategicMap * a = session->strategicMap.get();
    Surface * out = &game->surface;
    blit(out, &a->background, 0, 0, 0, false);

    for (int y = 0; y < strategic_map_layout::viewHeight; y++)
    {
        const int row = (y - a->y) * strategic_map_layout::mapHeight / a->height;

        for (int x = 0; x < canvas::width; x++)
        {
            a->scaled.at(y).at(x) =
                a->work.at((row * strategic_map_layout::mapWidth) + ((x - a->x) * strategic_map_layout::mapWidth / a->width));
        }
    }

    /* Refresh regiment zero before paying income. The attack prompt still covers that view
       after the defender is selected. */
    const int selected = game->screen == Screen::StrategicMapAttack ? 0 : session->force_index;
    const CampaignForce * force = &session->forces.at(selected);
    const Region * home = &session->regions.at(force->roster.region);
    std::array<int, map_limits::regionCount> offsets = {};

    for (int j = 0; j < session->force_count; j++)
    {
        const int i = a->marker_order.at(j);
        const int region = session->forces.at(i).roster.region;
        marker(game,
               &session->regions.at(region),
               0,
               i == selected ? strategic_map_rules::selectedTint : strategic_map_rules::normalTint,
               offsets.at(region));
        offsets.at(region) -= strategic_map_rules::iconOverlap;
    }

    /* Each occupied region reveals its own neighbors, independently
       of the selected regiment's movement shading. */
    for (int j = 0; j < map_limits::regionCount; j++)
    {
        if (offsets.at(j) == 0)
        {
            continue;
        }

        drawRewards(game, session, j);
    }

    /* Show mobile armies even beyond neighboring regions. The counterattack prompt still
       covers the previous Strategic Map. */
    for (int i = 0; (i < strategic_map_rules::regionLimit) && (game->screen != Screen::StrategicMapAttack); i++)
    {
        const Region * r = &session->regions.at(i);

        if (r->mobile.p == nullptr)
        {
            continue;
        }

        const DetachmentCard * last = findDetachmentCard(&game->catalog, r->mobileCardKey);

        if (last != nullptr)
        {
            marker(game,
                   r,
                   (last->icons.at(1) != 0U) ? art::iconIndex(last->icons.at(1)) : strategic_map_rules::defaultIcon,
                   strategic_map_rules::enemyTint,
                   offsets.at(i));
        }
    }

    memcpy(&out->pixels.at(strategic_map_layout::top), a->scaled.data(), sizeof a->scaled);

    drawStrategicMapControls(game, session, a, out, selected, force, home);
}

/* Play the lowest outstanding movie request first. After victory, play every request in
   that same order. */
void requestedScenes(Game * game, bool all)
{
    static const std::array<const char *, 18> scenes = {
        {
            "scene2a",
            "scene2b",
            "scene3a",
            "scene3b",
            "scene4a",
            "scene4b",
            "scene8a",
            "scene8b",
            "scene6a",
            "scene6b",
            "scene7a",
            "scene7b",
            "scene12b",
            "scene13a",
            "scene13b",
            "scene14a",
            "scene14b",
            "scene5",
        },
    };
    Session * session = &game->session;
    const uint32_t requests = session->scenes_requested & ~session->scenes_seen;

    for (unsigned i = 0; i < scenes.size(); i++)
    {
        if ((requests & binary::bit(i)) == 0U)
        {
            continue;
        }

        std::array<char, strategic_map_rules::nameBytes> name{};
        text::write(name, "video/%s.smk", scenes.at(i));
        playMovie(game, name.data());
        session->scenes_seen |= binary::bit(i);

        if (!all)
        {
            return;
        }
    }
}

/* The first reserve attacks the highest occupied region. Its detachment cards travel with
   it, but deployment uses the local grid. */
namespace
{

bool reserveAttack(Game * game)
{
    Session * session = &game->session;
    Region * reserve = &session->regions.at(strategic_map_rules::regionLimit);

    if ((session->force_count == 0) || (reserve->enemy.detachmentCount == 0) || (reserve->retained_count != 1))
    {
        return false;
    }

    int index = 0;

    for (int i = 1; i < session->force_count; i++)
    {
        if (session->forces.at(i).roster.region > session->forces.at(index).roster.region)
        {
            index = i;
        }
    }

    const int dest = session->forces.at(index).roster.region;

    if (static_cast<unsigned>(dest) >= strategic_map_rules::regionLimit)
    {
        return false;
    }

    Region * home = &session->regions.at(dest);

    if ((home->enemy.detachmentCount != 0) || (home->retained_count != 1))
    {
        return false;
    }

    Asset file;

    if (!readAsset(game->root, "globstr.res", &file))
    {
        return false;
    }

    const Reader strings = resource(file.asFile(), "Strings");
    std::array<char, strategic_map_rules::labelBytes> label{};
    std::array<char, strategic_map_rules::formatBytes> format{};
    const bool ok = message(strings, 0x3f6, label.data(), sizeof label) &&
                    message(strings, 0x2720, format.data(), sizeof format) && (strncmp(format.data(), "%s", 2) == 0);
    file = {};

    if (!ok)
    {
        return false;
    }

    const size_t title = strlen(label.data());
    const size_t suffix = strlen(&format.at(2));

    if (title + suffix >= sizeof session->caption)
    {
        return false;
    }

    memcpy(session->caption.data(), label.data(), title);
    memcpy(&session->caption.at(title), &format.at(2), suffix + 1);

    if (!layoutPrompt(game, session->caption.data()))
    {
        return false;
    }

    game->answers.front().rect.x = (canvas::width - game->answers.front().rect.w) / 2;
    selectForce(session, index);

    switch (home->scenario)
    {
        case strategic_map_rules::defaultScenario:
        case strategic_map_rules::eastScenario:
            home->scenario = strategic_map_rules::eastOrder;
            break;

        case strategic_map_rules::westScenario:
            home->scenario = strategic_map_rules::westOrder;
            break;

        case strategic_map_rules::southScenario:
            home->scenario = strategic_map_rules::southOrder;
            break;

        case strategic_map_rules::northScenario:
            home->scenario = strategic_map_rules::northOrder;
            break;

        default:
            home->scenario =
                strategic_map_rules::westOrder + (drawAt(&game->rng, "enemy_orders:1") % 4 * strategic_map_rules::orderStep);
            break;
    }

    memcpy(reserve->enemy.strips.data(), home->enemy.strips.data(), sizeof home->enemy.strips);
    home->enemy = reserve->enemy;
    home->mobile = reserve->retained;
    home->mobileCardKey = reserve->enemy.keys.at(reserve->enemy.detachmentCount - 1);
    home->mobile_kind = strategic_map_rules::attack;
    home->retained_count = strategic_map_rules::stacked;
    reserve->enemy = Regiment{};
    reserve->retained = Reader{};
    reserve->retained_count = 0;
    session->targets.front() = dest;
    session->targets.at(1) = session->targets.at(2) = 1;
    session->substep = 1;
    session->flags |= match_flag::defense;
    session->enemy_region = dest;
    game->screen = Screen::StrategicMapAttack;
    return true;
}

} // namespace

/* Resume with the next reserve after the defender closes the report. The second reserve
   assembles at the stronghold. */
bool resumeDefense(Game * game)
{
    Session * session = &game->session;

    if ((session->stage == strategic_map_rules::siegeStage) && (session->substep == 1))
    {
        Region * reserve = &session->regions.at(strategic_map_rules::reserveRegion);
        Region * fort = &session->regions.at(board::fortress);

        if ((reserve->retained_count != 1) || (fort->retained_count != 1) || (reserve->enemy.detachmentCount == 0))
        {
            return false;
        }

        fort->mobile = reserve->retained;
        fort->mobileCardKey = reserve->enemy.keys.at(reserve->enemy.detachmentCount - 1);
        fort->mobile_kind = strategic_map_rules::guard;
        fort->retained_count = strategic_map_rules::stacked;
        reserve->enemy = Regiment{};
        reserve->retained_count = 0;
        reserve->retained = Reader{};
    }

    session->substep = 0;
    session->flags &= ~match_flag::defense;
    selectForce(session, 0);
    return true;
}

/* Scan each distance layer in region order. Slot zero was preloaded before the loop, so
   the last of the eight links is unused. */
int regionHop(const Session * session, int origin, int goal)
{
    // The last three slots in the region table are outside the movement graph.
    constexpr int regionCount = 37;
    constexpr int usableLinks = 7;
    const auto isRegion = [](int index) { return (index >= 0) && (index < regionCount); };

    if (!isRegion(origin) || !isRegion(goal) || (goal == origin))
    {
        return -1;
    }

    std::array<int, regionCount> distance{};
    std::array<int, regionCount> parent{};
    distance.fill(regionCount);
    distance.at(origin) = 0;

    for (int depth = 0; (depth < regionCount) && (distance.at(goal) == regionCount); depth++)
    {
        for (int i = 0; i < regionCount; i++)
        {
            if (distance.at(i) != depth)
            {
                continue;
            }

            for (int j = 0; j < usableLinks; j++)
            {
                const int next = binary::signExtend(session->regions.at(i).neighbors.at(j));

                if (!isRegion(next))
                {
                    break;
                }

                if (distance.at(next) != regionCount)
                {
                    continue;
                }

                distance.at(next) = depth + 1;
                parent.at(next) = i;
            }
        }
    }

    if (distance.at(goal) == regionCount)
    {
        return -1;
    }

    while (parent.at(goal) != origin)
    {
        goal = parent.at(goal);
    }

    return goal;
}

namespace
{

int advanceMobile(Session * session)
{
    int goal = 0;

    for (int i = 0; i < session->force_count; i++)
    {
        goal = std::max<int>(session->forces.at(i).roster.region, goal);
    }

    session->targets.front() = goal;

    for (int i = 0; i < strategic_map_rules::reserveRegion; i++)
    {
        Region * from = &session->regions.at(i);

        if (binary::masked(from->mobile_kind, strategic_map_rules::guardBit) == 0)
        {
            continue;
        }

        const int dest = regionHop(session, i, goal);

        if ((dest < 0) || (session->regions.at(dest).retained_count != 1))
        {
            return -1;
        }

        Region * region = &session->regions.at(dest);
        region->mobile = from->mobile;
        region->mobileCardKey = from->mobileCardKey;
        region->mobile_kind = strategic_map_rules::guard;
        region->retained_count = strategic_map_rules::stacked;
        from->mobile = Reader{};
        from->mobileCardKey = 0;
        from->mobile_kind = 0;
        from->retained_count = 1;
        return dest;
    }

    return -1;
}

void playRandomScene(Game * game)
{
    static constexpr std::array scenes = {
        "video/scene12b.smk",
        "video/scene13a.smk",
        "video/scene13b.smk",
        "video/scene14a.smk",
        "video/scene14b.smk",
        "video/scene5.smk",
    };

    constexpr unsigned firstSceneBit = 26;
    constexpr uint32_t mask = UINT32_MAX << firstSceneBit;
    static_assert(firstSceneBit + scenes.size() == sizeof(mask) * binary::byteBits);
    auto & seen = game->session.scenes_seen;

    if ((seen & mask) == mask)
    {
        seen &= ~mask;
    }

    // Rejected duplicates still consume an RNG draw.
    while (true)
    {
        const int choice = drawAt(&game->rng, "one_scene:1") % static_cast<int>(scenes.size());
        const uint32_t bit = binary::bit(firstSceneBit + choice);

        if ((seen & bit) == 0U)
        {
            seen |= bit;
            playMovie(game, scenes.at(choice));
            return;
        }
    }
}

void finishIncome(Game * game, bool pointer, Session * session, StrategicMap * strategicMap)
{
    for (auto & company : session->reserves.records)
    {
        company.bytes.at(company.header + regiment_field::companyBytes - 1) = UINT8_MAX;
    }

    for (unsigned i = 0; i < session->reserve_detachments.count; i++)
    {
        session->reserve_detachments.records.at(i).at(reserve_field::region) = UINT8_MAX;
    }

    /* Record the scene choice even when movie playback is disabled. */
    if ((session->stage < strategic_map_rules::firstSceneStage) || (session->stage > strategic_map_rules::lastSceneStage))
    {
        const uint32_t requests = session->scenes_requested & ~session->scenes_seen;

        if (requests != 0U)
        {
            requestedScenes(game, false);
        }
        else
        {
            playRandomScene(game);
        }
    }
    else
    {
        static const std::array<const char *, 5> orders = {
            {
                "video/scene10.smk",
                "video/scene11.smk",
                "video/scene12a.smk",
                "video/scene9.smk",
                "video/scene15.smk",
            },
        };
        playMovie(game, orders.at(session->stage - strategic_map_rules::firstSceneStage));

        if ((session->stage == strategic_map_rules::siegeStage) && reserveAttack(game))
        {
            return;
        }
    }

    if ((session->stage > strategic_map_rules::siegeStage) && (advanceMobile(session) == 1))
    {
        bool defended = false;

        for (int i = 0; i < session->force_count; i++)
        {
            if (session->forces.at(i).roster.region == 1)
            {
                defended = true;
            }
        }

        if (!defended)
        {
            session->flags |= match_flag::defense;
            playMovie(game, "video/Scene18.smk");
            endTraining(game);
            return;
        }
    }

    loadBriefing(game);
    const int hit = pointer ? controlAt(strategicMap, game->x, game->y) : strategicMap->hover;
    strategicMap->clear_hint = hit == strategicMap->hover;
    strategicMap->hover = hit;
    strategicMap->focus = (strategicMap->hover != 0) && (strategicMap->hover != strategic_map_rules::mapControl)
                              ? strategicMap->hover
                              : firstControl(session);
    strategicMap->tint = false;
    strategicMap->width = canvas::width;
    strategicMap->height = strategic_map_layout::viewHeight;
    strategicMap->x = strategicMap->y = 0;
    shade(session);
}

void nextTurn(Game * game, bool pointer)
{
    Session * session = &game->session;
    StrategicMap * strategicMap = session->strategicMap.get();
    int income = 0;

    for (int i = 0; i < strategic_map_rules::regionLimit; i++)
    {
        if (session->regions.at(i).enemy.companies == 0U)
        {
            income += session->regions.at(i).income;
        }
    }

    game->screen = Screen::StrategicMap;

    if ((session->stage == UINT8_MAX) || (session->budget < -income) || ((income > 0) && (session->budget > INT_MAX - income)))
    {
        return;
    }

    session->stage++;
    strategicMap->renewed = true;

    for (int i = 0; i < session->force_count; i++)
    {
        session->forces.at(i).actions = 1;
    }

    selectForce(session, 0);
    strategicMap->back_enabled = false;
    shade(session);
    strategicMap->previous_budget = session->budget;
    session->budget += income;

    finishIncome(game, pointer, session, strategicMap);
}

void beginAttack(Game * game, int region)
{
    game->screen = Screen::StrategicMap;

    if (!attackRegion(game, region))
    {
        strcpy(game->notice.data(), "Cannot prepare the selected regional battle.");
    }
}

/* The transfer warning precedes the action debit and setup. The strategic map already owns
   the left and right button images. */
void confirmOrders(Game * game, int region)
{
    Session * session = &game->session;
    StrategicMap * strategicMap = session->strategicMap.get();
    const int lists = static_cast<int>(!(session->reserve_detachments.count == 0U)) +
                      (2 * static_cast<int>(!session->reserves.records.empty()));

    if (lists == 0)
    {
        beginAttack(game, region);
        return;
    }

    if (!message(resource(strategicMap->strings.asFile(), "StratMapStr"),
                 strategic_map_rules::reserveMessage + lists,
                 session->caption.data(),
                 sizeof session->caption) ||
        !layoutPrompt(game, session->caption.data()))
    {
        return;
    }

    for (int i = 0; i < 2; i++)
    {
        strategicMap->arrows.at(i).mirror(
            game->answers.at(i), game->answers.at(1 - i).rect, strategicMap->controls.at(1 - i).art.asImage());
    }

    strategicMap->attack_target = region;
    game->focus = game->pressed = 0;
    game->screen = Screen::StrategicMapOrders;
}

void boundStrategicMap(StrategicMap * strategicMap)
{
    strategicMap->x = std::min(strategicMap->x, 0);

    strategicMap->x = std::max(strategicMap->x, canvas::width - strategicMap->width);

    strategicMap->y = std::min(strategicMap->y, 0);

    strategicMap->y = std::max(strategicMap->y, strategic_map_layout::viewHeight - strategicMap->height);
}

// Center on the original marker coordinates even at middle zoom.
void centerForce(Session * session)
{
    StrategicMap * strategicMap = session->strategicMap.get();
    const Region * home = &session->regions.at(session->roster.front().region);
    strategicMap->x = (canvas::width / 2) - home->x;
    strategicMap->y = (strategic_map_layout::viewHeight / 2) - home->y;
    boundStrategicMap(strategicMap);
    shade(session);
}

/* Append the moved marker at its destination without reordering the strategic table or the
   other markers. */
void moveRegiment(Session * session, int region)
{
    StrategicMap * strategicMap = session->strategicMap.get();
    CampaignForce * force = &session->forces.at(session->force_index);

    for (int i = 0; i < session->force_count; i++)
    {
        if (std::cmp_not_equal(strategicMap->marker_order.at(i), session->force_index))
        {
            continue;
        }

        memmove(&strategicMap->marker_order.at(i),
                std::span{strategicMap->marker_order}.subspan(i + 1).data(),
                session->force_count - i - 1);
        strategicMap->marker_order.at(session->force_count - 1) = session->force_index;
        break;
    }

    force->roster.region = session->roster.front().region = region;
    force->actions = strategicMap->actions = 0;
    centerForce(session);
}

} // namespace

namespace
{

bool handleAttackPrompt(Game * game, Input input, const Session * session)
{
    if ((game->screen == Screen::StrategicMapAttack) || (game->screen == Screen::StrategicMapSpent))
    {
        const Rect rect = game->answers.front().rect;
        const bool inside =
            (input.x >= rect.x) && (input.x < rect.x + rect.w) && (input.y >= rect.y) && (input.y < rect.y + rect.h);

        if ((input.type == EventType::Move) || (input.type == EventType::Down) || (input.type == EventType::Up))
        {
            game->x = input.x;
            game->y = input.y;
        }

        if ((input.type == EventType::Down) && inside)
        {
            game->pressed = game->answers.front().command;
        }

        const bool accept = ((input.type == EventType::Key) &&
                             ((input.key == key_code::enter) ||
                              ((game->screen == Screen::StrategicMapSpent) && (input.key == key_code::escape)))) ||
                            ((input.type == EventType::Up) && inside && (game->pressed != 0));

        if ((input.type == EventType::Up) || accept)
        {
            game->pressed = 0;
        }

        if (accept && (game->screen == Screen::StrategicMapSpent))
        {
            game->screen = Screen::StrategicMap;
        }
        else if (accept && !attackRegion(game, session->enemy_region))
        {
            strcpy(game->notice.data(), "Cannot prepare the defending army.");
        }

        return true;
    }

    return false;
}

void handleOrdersPrompt(Game * game, Input input, const StrategicMap * strategicMap, bool & accept, bool & cancel)
{
    if ((input.type == EventType::Move) || (input.type == EventType::Down) || (input.type == EventType::Up))
    {
        game->x = input.x;
        game->y = input.y;
        const auto & buttons = game->screen == Screen::StrategicMapOrders ? strategicMap->arrows : game->answers;

        for (int i = 0; i < 2; i++)
        {
            const Rect r = buttons.at(i).rect;

            if ((input.x < r.x) || (input.x >= r.x + r.w) || (input.y < r.y) || (input.y >= r.y + r.h))
            {
                continue;
            }

            game->focus = i;

            if (input.type == EventType::Down)
            {
                game->pressed = buttons.at(i).command;
            }

            if ((input.type == EventType::Up) && (game->pressed == buttons.at(i).command))
            {
                accept = (i == 0);
                cancel = (i != 0);
            }
        }

        if (input.type == EventType::Up)
        {
            game->pressed = 0;
        }
    }

    if (cancel)
    {
        game->screen = Screen::StrategicMap;
    }
    else if (accept && (game->screen == Screen::StrategicMapOrders))
    {
        beginAttack(game, strategicMap->attack_target);
    }
    else if (accept && (game->screen == Screen::StrategicMapExit))
    {
        game->pointer_moved = false;
        endTraining(game);
    }
    else if (accept)
    {
        nextTurn(game, input.type == EventType::Up);
    }
}

bool handleStrategicMapKey(Game * game, Input input, Session * session, StrategicMap * strategicMap, int & id)
{
    switch (input.key)
    {
        case 'o':
            id = strategic_map_rules::options;
            break;

        case 'h':
            id = strategic_map_rules::codexButton;
            break;

        case 'b':
            id = strategic_map_rules::previousForce;
            break;

        case 'n':
            id = strategic_map_rules::nextForce;
            break;

        case 'v':
            strategicMap->tint = !strategicMap->tint;
            shade(session);
            return true;

        case 's':
            id = strategic_map_rules::save;
            break;

        case 'l':
            id = strategic_map_rules::load;
            break;

        case 'q':
            id = strategic_map_rules::quit;
            break;

        case 'z':
            id = strategic_map_rules::zoomIn;
            break;

        case 'x':
            id = strategic_map_rules::zoomOut;
            break;

        case '1':
        case '2':
        case '3':
        case '4':
            id = strategic_map_rules::firstCompany + input.key - '1';
            break;

        case key_code::escape:
            if (layoutPrompt(game, strategicMap->leave.data()))
            {
                game->screen = Screen::StrategicMapExit;
            }

            return true;

        default:
            break;
    }

    return false;
}

void canFocusControl(const Session * session, StrategicMap * strategicMap, int hit)
{
    if ((hit != 0) && (hit != strategic_map_rules::mapControl) &&
        ((hit != strategic_map_rules::previousForce) || (session->force_index != 0)) &&
        ((hit != strategic_map_rules::nextForce) || (session->force_index + 1 < session->force_count)))
    {
        strategicMap->focus = hit;
    }
}

bool handleMapPointer(Game * game, Input input, Session * session, StrategicMap * strategicMap)
{
    const int x = (input.x - strategicMap->x) * strategic_map_layout::mapWidth / strategicMap->width;
    const int y =
        (input.y - strategic_map_layout::top - strategicMap->y) * strategic_map_layout::mapHeight / strategicMap->height;
    const int region = strategicMap->mask.at((y * strategic_map_layout::mapWidth) + x) - 16;

    if (static_cast<unsigned>(region) >= map_limits::regionCount)
    {
        return true;
    }

    const int index = hitMarker(session, region, x, y);

    if (index >= 0)
    {
        selectForce(session, index);
        strategicMap->back_enabled = index != 0;
        centerForce(session);
        return true;
    }

    const Region * home = &session->regions.at(session->roster.front().region);

    for (int j = 0; j < board::directions; j++)
    {
        if (home->neighbors.at(j) != region)
        {
            continue;
        }

        if (strategicMap->actions == 0)
        {
            if (!message(resource(strategicMap->strings.asFile(), "StratMapStr"),
                         strategic_map_rules::attackMessage,
                         session->caption.data(),
                         sizeof session->caption) ||
                !layoutPrompt(game, session->caption.data()))
            {
                return true;
            }

            game->answers.front().rect.x = (canvas::width - game->answers.front().rect.w) / 2;
            game->focus = game->pressed = 0;
            game->screen = Screen::StrategicMapSpent;
        }
        else if ((session->regions.at(region).enemy.companies != 0U) || (session->regions.at(region).mobile.p != nullptr))
        {
            if (session->local.front() != nullptr)
            {
                confirmOrders(game, region);
            }
        }
        else
        {
            moveRegiment(session, region);
        }

        return true;
    }

    return false;
}

bool navigateForces(Game * game, Session * session, StrategicMap * strategicMap, int id)
{
    if ((id == strategic_map_rules::previousForce) || (id == strategic_map_rules::nextForce))
    {
        const int index = session->force_index + (id == 101 ? 1 : -1);

        if ((index < 0) || (index >= session->force_count))
        {
            return true;
        }

        selectForce(session, index);
        strategicMap->back_enabled = index != 0;
        strategicMap->focus =
            (strategicMap->hover != 0) && (strategicMap->hover != strategic_map_rules::mapControl) ? strategicMap->hover : id;
        centerForce(session);
        return true;
    }

    if ((id >= strategic_map_rules::firstCompany) && (id < strategic_map_rules::pastCompanies))
    {
        if (((session->roster.front().mask & binary::bit(id - strategic_map_rules::firstCompany)) != 0) &&
            !editCompany(game, id - strategic_map_rules::firstCompany))
        {
            strcpy(game->notice.data(), "Cannot open the company editor.");
        }

        return true;
    }

    return false;
}

void dispatchStrategicMapCommand(Game * game, StrategicMap * strategicMap, int id)
{
    if (id == strategic_map_rules::options)
    {
        game->setup.parent = Screen::StrategicMap;
        game->pressed = 0;
        openSetup(game, Screen::Campaign);
        return;
    }

    if (id == strategic_map_rules::codexButton)
    {
        codex::openFromMap(*game, nullptr);
        return;
    }

    if ((id != 0) && (id != strategic_map_rules::mapControl))
    {
        strategicMap->focus = id;
    }

    if ((id == strategic_map_rules::save) || (id == strategic_map_rules::load))
    {
        strategicMap->briefing = true;
        openPicker(game, id == strategic_map_rules::save);
    }

    if ((id == strategic_map_rules::quit) && layoutPrompt(game, strategicMap->turn.data()))
    {
        game->screen = Screen::StrategicMapTurn;
    }

    if ((id == strategic_map_rules::zoomIn) || (id == strategic_map_rules::zoomOut))
    {
        const int oldW = strategicMap->width;
        const int oldH = strategicMap->height;

        if (id == strategic_map_rules::zoomIn)
        {
            strategicMap->width = oldW == canvas::width ? strategic_map_rules::middleWidth : strategic_map_layout::mapWidth;
            strategicMap->height =
                oldH == strategic_map_layout::viewHeight ? strategic_map_rules::middleHeight : strategic_map_layout::mapHeight;
        }
        else
        {
            strategicMap->width = oldW == strategic_map_layout::mapWidth ? strategic_map_rules::middleWidth : canvas::width;
            strategicMap->height =
                oldH == strategic_map_layout::mapHeight ? strategic_map_rules::middleHeight : strategic_map_layout::viewHeight;
        }

        strategicMap->x = strategicMap->x * strategicMap->width / oldW;
        strategicMap->y = strategicMap->y * strategicMap->height / oldH;
        boundStrategicMap(strategicMap);
    }
}

} // namespace

namespace
{

void dispatchStrategicMapInput(Game * game, Input input, Session * session, StrategicMap * strategicMap)
{
    int id = 0;

    if (input.type == EventType::Key)
    {
        if (handleStrategicMapKey(game, input, session, strategicMap, id))
        {
            return;
        }
    }
    else
    {
        game->x = input.x;
        game->y = input.y;
        const int hit = controlAt(strategicMap, input.x, input.y);

        if (hit != strategicMap->hover)
        {
            strategicMap->clear_hint = false;
        }

        strategicMap->hover = hit;

        canFocusControl(session, strategicMap, hit);

        if ((hit == strategic_map_rules::mapControl) && (input.type == EventType::Down) && (input.x >= 0) &&
            (input.x < canvas::width))
        {
            if (handleMapPointer(game, input, session, strategicMap))
            {
                return;
            }

            return;
        }

        if (input.type == EventType::Down)
        {
            game->pressed = strategicMap->hover;
        }

        if (input.type != EventType::Up)
        {
            return;
        }

        if (game->pressed == strategicMap->hover)
        {
            id = strategicMap->hover;
        }

        game->pressed = 0;
    }

    if (navigateForces(game, session, strategicMap, id))
    {
        return;
    }

    dispatchStrategicMapCommand(game, strategicMap, id);
}

} // namespace

void map_input::scrollStrategicMap(Session & session, int horizontal, int vertical)
{
    constexpr int dwellTicks = 25;
    constexpr int speedInterval = 16;
    constexpr int maximumTicks = 73;
    auto & view = *session.strategicMap;

    if (((horizontal == 0) && (vertical == 0)) || (view.width == canvas::width))
    {
        session.edgeTicks = 0;
        return;
    }

    if (session.edgeTicks > dwellTicks)
    {
        const int speed = 7 + ((session.edgeTicks - dwellTicks) / speedInterval);
        view.x -= horizontal * speed;
        view.y -= vertical * speed;
        boundStrategicMap(&view);
    }

    session.edgeTicks = std::min(session.edgeTicks + 1, maximumTicks);
}

void handleStrategicMapInput(Game * game, Input input)
{
    Session * session = &game->session;
    StrategicMap * strategicMap = session->strategicMap.get();

    if (input.type == EventType::Quit)
    {
        endTraining(game);
        return;
    }

    if (game->screen != Screen::StrategicMap)
    {
        if (handleAttackPrompt(game, input, session))
        {
            return;
        }

        bool accept = (input.type == EventType::Key) && (input.key == key_code::enter) && (game->focus == 0);
        bool cancel = (input.type == EventType::Key) &&
                      ((input.key == key_code::escape) || ((input.key == key_code::enter) && (game->focus != 0)));

        if ((input.type == EventType::Key) && (input.key == strategic_map_rules::tabKey))
        {
            game->focus = binary::toggleLowBit(game->focus);
        }

        handleOrdersPrompt(game, input, strategicMap, accept, cancel);

        if (cancel || accept)
        {
            game->focus = game->pressed = 0;
        }

        return;
    }

    dispatchStrategicMapInput(game, input, session, strategicMap);
}
