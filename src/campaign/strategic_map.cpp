#include "fl/campaign/strategic_map.hpp"
#include "campaign/map_layout.hpp"
#include "campaign/view.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/regiments.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/platform/files.hpp"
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
constexpr int firstRegionColour = 16;
constexpr unsigned colourMask = 0x7fffU;
constexpr unsigned opaqueMask = 0xffdfU;
constexpr int imperialStart = 11000;
constexpr int imperialEnd = 12000;
constexpr int orkStart = 13000;
constexpr int orkEnd = 14000;
constexpr int regimentLabel = 0x401;
constexpr int minimumNames = 5;
constexpr int companyCommanderLabel = 0x404;
constexpr int startingDetachments = 7;
constexpr int reinforced = 16;
constexpr int previousCampaignRegiment = 100;
constexpr int nextCampaignRegiment = 101;
constexpr int singleCampaignRegiment = 2200;
constexpr int companyBottom = 475;
constexpr int companyPitch = 99;
constexpr int companyWidth = 84;
constexpr int firstCompany = 200;
constexpr int mapControl = 114;
constexpr int pathBytes = 40;
constexpr int leaveMessage = 10007;
constexpr int friendlyMessage = 1013;
constexpr int dialogHeaderBytes = 10;
constexpr int dialogEntries = 15;
constexpr int doneStatus = 126;
constexpr int readyStatus = 127;
constexpr int campaignTurnMessage = 128;
constexpr int campaignRegimentLimit = 16;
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
constexpr int siegeTurn = 9;
constexpr int reserveRegion = 37;
constexpr int guard = 0x30;
constexpr unsigned guardBit = 0x20U;
constexpr int firstCinematicTurn = 8;
constexpr int lastCinematicTurn = 12;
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

namespace
{

void storeCampaignRegiment(Session * session, int actions)
{
    CampaignRegiment * campaignRegiment = &session->campaignRegiments.at(session->campaignRegimentIndex);
    campaignRegiment->source = session->armies.front().source;
    campaignRegiment->actions = actions;
    campaignRegiment->roster = session->armies.front().roster;
    campaignRegiment->companies = session->armies.front().companies;
    memcpy(campaignRegiment->name.data(), session->regiment.data(), sizeof campaignRegiment->name);
    memcpy(campaignRegiment->labels.data(), session->view.casualtyScreen.labels.data(), sizeof campaignRegiment->labels);
    const Army & army = session->armies.front();
    campaignRegiment->cards = army.cards;
    campaignRegiment->company = army.company;
    campaignRegiment->detachmentSlots = army.detachmentSlots;
}

void moveCard(Army & player, int destination, int source)
{
    RegimentRoster * army = &player.roster;
    player.cards.at(destination) = player.cards.at(source);
    player.company.at(destination) = player.company.at(source);
    player.detachmentSlots.at(destination) = player.detachmentSlots.at(source);
    army->status.at(destination) = army->status.at(source);
    army->experience.at(destination) = army->experience.at(source);
    army->serial.at(destination) = army->serial.at(source);
    army->strength.at(destination) = army->strength.at(source);
    army->hasMissingUnits.at(destination) = army->hasMissingUnits.at(source);
    army->live.at(destination) = army->live.at(source);
    army->tail.at(destination) = army->tail.at(source);
    memcpy(army->detachmentCommanders.at(destination).data(),
           army->detachmentCommanders.at(source).data(),
           sizeof army->detachmentCommanders.at(destination));
}

} // namespace

void moveCard(Session * session, int destination, int source)
{
    moveCard(session->armies.front(), destination, source);
}

/* Wait until the Casualty Screen has used the tactical indices. Select the vacated detachment slot without
   renumbering surviving detachments. */
void finishCampaignRegiment(Session * session)
{
    CampaignRegiment * campaignRegiment = &session->campaignRegiments.at(session->campaignRegimentIndex);
    Army & player = session->armies.at(session->viewer);
    RegimentRoster * army = &player.roster;
    int count = 0;

    for (int i = 0; (i < board::detachmentSlots) && (campaignRegiment->cards.at(i) != nullptr); i++)
    {
        army->experience.at(i) = session->view.casualtyScreen.rank.at(i);

        if (army->strength.at(i) == 0U)
        {
            army->currentDetachmentSlot.at(campaignRegiment->company.at(i)) = campaignRegiment->detachmentSlots.at(i) - 1;
            continue;
        }

        if (i != count)
        {
            moveCard(player, count, i);
        }

        count++;
    }

    std::ranges::fill(std::span{player.cards}.subspan(count), nullptr);

    if (session->viewer != 0)
    {
        campaignRegiment->roster = *army;
        campaignRegiment->cards = player.cards;
        campaignRegiment->company = player.company;
        campaignRegiment->detachmentSlots = player.detachmentSlots;
    }
    else
    {
        storeCampaignRegiment(session, campaignRegiment->actions);
    }
}

void selectCampaignRegiment(Session * session, int index)
{
    const CampaignRegiment * campaignRegiment = &session->campaignRegiments.at(index);
    session->campaignRegimentIndex = index;
    session->armies.front().source = campaignRegiment->source;
    const int balance = session->armies.front().roster.resourcePoints;
    session->armies.front().roster = campaignRegiment->roster;
    session->armies.front().roster.resourcePoints = balance;
    session->armies.front().companies = campaignRegiment->companies;

    if (session->strategicMap)
    {
        session->strategicMap->actions = campaignRegiment->actions;
    }

    memcpy(session->regiment.data(), campaignRegiment->name.data(), sizeof campaignRegiment->name);
    memcpy(session->view.casualtyScreen.labels.data(), campaignRegiment->labels.data(), sizeof campaignRegiment->labels);
    Army & army = session->armies.front();
    army.cards = campaignRegiment->cards;
    army.company = campaignRegiment->company;
    army.detachmentSlots = campaignRegiment->detachmentSlots;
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
        if ((static_cast<unsigned>(strategicMap->mask.at(i) - strategic_map_rules::firstRegionColour) <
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
               (strategicMap->mask.at(i) == region + strategic_map_rules::firstRegionColour))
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
                composite(tint, binary::masked(strategicMap->work.at(i), strategic_map_rules::colourMask));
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
    const Region * home = &session->regions.at(session->armies.front().roster.region);

    for (int j = 0; j < board::directions; j++)
    {
        if (static_cast<unsigned>(home->neighbours.at(j)) < map_limits::regionCount)
        {
            adjacent.at(static_cast<int>(home->neighbours.at(j))) = true;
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

bool restoreGarrison(Region & home, const Catalogue & catalogue)
{
    Reader garrison = readerOf(home.garrisonData);
    Regiment army{};

    if (!readRegiment(&garrison, &army, &catalogue) || (garrison.left != 0U))
    {
        return false;
    }

    /* The backing stream predates any conquest in this process. */
    if (home.garrisonDefeated)
    {
        clearCompanies(&army);
    }

    home.enemy = army;
    return true;
}

} // namespace

/* Leave the defeated static regiment and its deployment grid in the region. A whole
   reward regiment becomes another player regiment. */
bool settleRegion(Game * game)
{
    Session * session = &game->session;
    Region * home = &session->regions.at(session->enemyRegion);

    if (!home->mobile.empty())
    {
        if (!restoreGarrison(*home, game->catalogue))
        {
            return false;
        }

        home->mobile.clear();
        home->mobileCardKey = 0;
        home->mobileKind = 0;
        home->garrisonCount = 1;

        if ((home->enemy.companies != 0U) || ((session->flags & session_flag::defence) != 0))
        {
            return true;
        }
    }

    if ((home->garrisonData.size() < regiment_record::bytes) || (home->garrisonCount != 1))
    {
        return false;
    }

    if (!home->rewardRegiment.empty())
    {
        Reader source = readerOf(home->rewardRegiment);

        if ((storage::at(source.remaining(), regiment_record::actions) >= 2) || !session->awarded_army.empty() ||
            !readRegiment(&source, &session->view.casualtyScreen.reward, &game->catalogue) || (source.left != 0U))
        {
            return false;
        }

        session->awarded_army = std::exchange(home->rewardRegiment, {});
    }

    session->armies.front().roster.region = session->enemyRegion;
    session->scenes_requested |= home->scenes;
    /* Capturing removes the companies, not the local deployment strips.
       A later counterattack uses them even without a strategic map reload. */
    home->garrisonDefeated = true;
    clearCompanies(&home->enemy);

    for (unsigned i = 0; i < home->rewardCount; i++)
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

/* The opening regiment is replaced, not augmented. */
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

    Reader companyCommanders = {.p = file.bytes, .left = file.size, .failed = false};
    unsigned count = dword(&companyCommanders);
    RegimentRoster replacement = {.mask = 3, .currentCompany = 1};
    RegimentRoster * army = &replacement;
    bool ok =
        (count >= strategic_map_rules::minimumNames) && (count * record_size::companyCommanderBytes == companyCommanders.left);

    for (int i = 0; ok && (i < 2); i++)
    {
        memcpy(
            army->companyCommander.at(i).data(),
            std::span{companyCommanders.p, companyCommanders.left}.subspan(record_size::companyCommanderBytes * 4 * i).data(),
            map_limits::companyCommanderBytes);
        auto & label = session->view.casualtyScreen.labels.at(i);
        label.front().front() = static_cast<char>('1' + i);
        label.front().at(1) = 0;
        ok = message(names, strategic_map_rules::companyCommanderLabel + (3 * i), label.at(1).data(), record_size::titleBytes);
    }

    file = {};

    if (!ok || !readAsset(game->root, "dat/dtchldr.dat", &file))
    {
        return false;
    }

    Reader pool = {.p = file.bytes, .left = file.size, .failed = false};
    count = dword(&pool);
    storage::Buffer<uint8_t> used;

    if ((count != 0U) && (count * record_size::detachmentCommanderBytes == pool.left))
    {
        used.allocate(count);
    }

    ok = static_cast<bool>(used);

    /* Detachment commander names stay in use for the life of the process. Saves restore the names but not the claim bits. */
    if (ok && !session->restored)
    {
        for (size_t j = 0; j < count; j++)
        {
            for (int i = 0; i < 4; i++)
            {
                if (strncmp(text::field<record_size::titleBytes>(
                                std::span{pool.p, pool.left}.subspan((record_size::detachmentCommanderBytes * j) +
                                                                     sizeof(uint32_t)))
                                .data(),
                            session->armies.front().roster.detachmentCommanders.at(i).data(),
                            record_size::titleBytes) == 0)
                {
                    used.at(j) = 1;
                }
            }
        }
    }

    static constexpr std::array<int, 7> keys = {{0x2b5c, 0x2b78, 0x2b9b, 0x2b64, 0x2b98, 0x2b60, 0x2b64}};
    session->armies.front().cards.fill(nullptr);

    for (int i = 0; ok && (i < strategic_map_rules::startingDetachments); i++)
    {
        const DetachmentCard * card = findDetachmentCard(&game->catalogue, keys.at(i));
        ok = (card != nullptr) && (card->count != 0);

        if (!ok)
        {
            break;
        }

        session->armies.front().cards.at(i) = card;
        army->experience.at(i) = card->experience;
        army->strength.at(i) = card->count;
        army->live.at(i) = regiment_record::liveUnits(card->count);
        session->armies.front().company.at(i) = i / 4;
        army->currentDetachmentSlot.at(i / 4) = i % 4;
        army->nextSerial.at(i / 4) = (i % 4) + 2;
        session->armies.front().detachmentSlots.at(i) = army->serial.at(i) = (i % 4) + 1;
        const auto name = chooseName(&game->random, pool, used, card->nationality);
        text::write(army->detachmentCommanders.at(i), "%s", name.data());
    }

    file = {};
    session->armies.front().roster = replacement;
    session->armies.front().companies = 2;
    session->flags = strategic_map_rules::reinforced;
    session->scenes_seen |= 1U;
    session->armies.front().source.clear();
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
    if ((session->campaignRegimentIndex != 0) || session->strategicMap->back_enabled)
    {
        return strategic_map_rules::previousCampaignRegiment;
    }

    return session->campaignRegimentCount > 1 ? strategic_map_rules::nextCampaignRegiment
                                              : strategic_map_rules::singleCampaignRegiment;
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

    for (int j = 0; j < session->campaignRegimentCount; j++)
    {
        const int i = session->strategicMap->marker_order.at(j);

        if (std::cmp_not_equal(session->campaignRegiments.at(i).roster.region, region))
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
    const Region * home = &session->regions.at(session->armies.front().roster.region);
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
            text, strategic_map_rules::doneStatus, strategicMap->status.front().data(), sizeof strategicMap->status.front()) ||
        !message(
            text, strategic_map_rules::readyStatus, strategicMap->status.at(1).data(), sizeof strategicMap->status.at(1)) ||
        !message(text,
                 strategic_map_rules::campaignTurnMessage,
                 strategicMap->campaignTurnPrompt.data(),
                 sizeof strategicMap->campaignTurnPrompt))
    {
        return false;
    }

    if (!campaign_view::loadControls(game->root, strategicMap, dialog))
    {
        return false;
    }

    if (reinforce && !reinforcements(game))
    {
        return false;
    }

    if (session->campaignRegimentCount == 0)
    {
        session->campaignRegimentCount = 1;
        storeCampaignRegiment(session, 1);
    }

    if (!session->awarded_army.empty())
    {
        Reader source = readerOf(session->awarded_army);

        if (session->campaignRegimentCount >= strategic_map_rules::campaignRegimentLimit)
        {
            return false;
        }

        CampaignRegiment * reward = &session->campaignRegiments.at(session->campaignRegimentCount);

        if (!readCampaignRegiment(reward, &source, &game->catalogue) || (source.left != 0U))
        {
            return false;
        }

        reward->roster.region = session->armies.front().roster.region;
        reward->actions = 0;
        session->campaignRegimentCount++;
    }

    /* A reward regiment is added before the attacker moves in. Reloading
       rebuilds the regional lists from the stored transfer list. */
    for (int i = 0; i < session->campaignRegimentCount; i++)
    {
        strategicMap->marker_order.at(i) = (!session->awarded_army.empty()) ? session->campaignRegimentCount - i - 1 : i;
    }

    strategicMap->actions = session->campaignRegiments.at(session->campaignRegimentIndex).actions;
    /* Update Back before clamping a removed army's index. That enabled state survives until
       the next selection. */
    strategicMap->back_enabled = (session->campaignRegimentIndex != 0) ||
                                 (!session->victory && (session->turn != 0) && (session->campaignRegimentCount == 1));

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

    if ((session->view.small_font.bytes == nullptr) && !readAsset(game->root, "char77.fnt", &session->view.small_font))
    {
        return false;
    }

    if (!loadWallpaper(*game, false))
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
    /* Returning from the Casualty Screen refreshes the control under the cursor, even when the player used
       only the keyboard since loading. */
    strategicMap->clear_hint = strategicMap->briefing = false;
    strategicMap->hover =
        (game->cursor_moved || (game->screen == Screen::CasualtyScreen)) ? controlAt(strategicMap, game->x, game->y) : 0;
    strategicMap->focus = (strategicMap->hover == strategic_map_rules::mapControl) || (strategicMap->hover == 0)
                              ? firstControl(session)
                              : strategicMap->hover;
    game->pressed = game->focus = 0;
    game->screen = Screen::StrategicMap;
    shade(session);
}

/* Play the lowest outstanding cinematic request first. After victory, play every request in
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
        campaign_view::playScene(game, name.data());
        session->scenes_seen |= binary::bit(i);

        if (!all)
        {
            return;
        }
    }
}

namespace
{

int leadingRegiment(const Session & session)
{
    int index = 0;

    for (int i = 1; i < session.campaignRegimentCount; i++)
    {
        if (session.campaignRegiments.at(i).roster.region > session.campaignRegiments.at(index).roster.region)
        {
            index = i;
        }
    }

    return index;
}

bool announceAttack(Game * game, int index, const Regiment & attackers)
{
    Session * session = &game->session;
    const int destination = session->campaignRegiments.at(index).roster.region;

    Region * home = &session->regions.at(destination);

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

    if (title + suffix >= sizeof session->view.caption)
    {
        return false;
    }

    memcpy(session->view.caption.data(), label.data(), title);
    memcpy(&session->view.caption.at(title), &format.at(2), suffix + 1);

    if (!campaign_view::prepareNotice(game))
    {
        return false;
    }

    selectCampaignRegiment(session, index);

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
                strategic_map_rules::westOrder + (drawAt(&game->random, "enemy_orders:1") % 4 * strategic_map_rules::orderStep);
            break;
    }

    const auto strips = home->enemy.strips;
    home->enemy = attackers;
    home->enemy.strips = strips;
    home->mobileCardKey = attackers.keys.at(attackers.detachmentCount - 1);
    home->mobileKind = strategic_map_rules::attack;
    home->garrisonCount = strategic_map_rules::stacked;
    session->targets.front() = destination;
    session->targets.at(1) = session->targets.at(2) = 1;
    session->substep = 1;
    session->flags |= session_flag::defence;
    session->enemyRegion = destination;
    game->screen = Screen::StrategicMapAttack;
    return true;
}

bool reserveAttack(Game * game)
{
    Session & session = game->session;
    Region & reserve = session.regions.at(strategic_map_rules::regionLimit);

    if ((session.campaignRegimentCount == 0) || (reserve.enemy.detachmentCount == 0) || (reserve.garrisonCount != 1))
    {
        return false;
    }

    const int index = leadingRegiment(session);
    const int destination = session.campaignRegiments.at(index).roster.region;

    if (destination >= strategic_map_rules::regionLimit)
    {
        return false;
    }

    Region & home = session.regions.at(destination);

    if ((home.enemy.detachmentCount != 0) || (home.garrisonCount != 1) || !announceAttack(game, index, reserve.enemy))
    {
        return false;
    }

    home.mobile = std::exchange(reserve.garrisonData, {});
    reserve.enemy = Regiment{};
    reserve.garrisonCount = 0;
    return true;
}

bool mobileOrders(Game * game);

} // namespace

/* Resume with the next reserve after the defender closes the Casualty Screen. The second reserve
   assembles at the stronghold. */
bool resumeDefence(Game * game)
{
    Session * session = &game->session;

    if ((session->campaignTurn == strategic_map_rules::siegeTurn) && (session->substep == 1))
    {
        Region * reserve = &session->regions.at(strategic_map_rules::reserveRegion);
        Region * fort = &session->regions.at(board::fortress);

        if ((reserve->garrisonCount != 1) || (fort->garrisonCount != 1) || (reserve->enemy.detachmentCount == 0))
        {
            return false;
        }

        fort->mobile = std::exchange(reserve->garrisonData, {});
        fort->mobileCardKey = reserve->enemy.keys.at(reserve->enemy.detachmentCount - 1);
        fort->mobileKind = strategic_map_rules::guard;
        fort->garrisonCount = strategic_map_rules::stacked;
        reserve->enemy = Regiment{};
        reserve->garrisonCount = 0;
    }

    if (!session->victory && !restoreGarrison(session->regions.at(session->enemyRegion), game->catalogue))
    {
        return false;
    }

    selectCampaignRegiment(session, 0);

    if (!openStrategicMap(game, false))
    {
        return false;
    }

    mobileOrders(game);
    return true;
}

namespace
{

int advanceMobile(Session * session)
{
    const int goal = session->campaignRegiments.at(leadingRegiment(*session)).roster.region;
    session->targets.front() = goal;

    for (int i = 0; i < strategic_map_rules::reserveRegion; i++)
    {
        Region * from = &session->regions.at(i);

        if (from->mobile.empty() || (binary::masked(from->mobileKind, strategic_map_rules::guardBit) == 0))
        {
            continue;
        }

        const int destination = regionHop(session, i, goal);

        if ((destination < 0) || (session->regions.at(destination).garrisonCount != 1))
        {
            continue;
        }

        Region * region = &session->regions.at(destination);
        region->mobile = std::exchange(from->mobile, {});
        region->mobileCardKey = from->mobileCardKey;
        region->mobileKind = strategic_map_rules::attack;
        region->garrisonCount = strategic_map_rules::stacked;
        from->mobileCardKey = 0;
        from->mobileKind = 0;
        from->garrisonCount = 1;
        return destination;
    }

    return -1;
}

bool mobileOrders(Game * game)
{
    Session & session = game->session;
    constexpr int attempts = 3;
    for (int attempt = 0; (session.campaignTurn > strategic_map_rules::siegeTurn) && (attempt < attempts); ++attempt)
    {
        const int destination = advanceMobile(&session);
        if (destination < 0)
        {
            break;
        }

        const auto regiments = std::span{session.campaignRegiments}.first(session.campaignRegimentCount);
        const auto defender = std::ranges::find_if(regiments,
                                                   [destination](const CampaignRegiment & regiment)
                                                   { return std::cmp_equal(regiment.roster.region, destination); });
        if (defender != regiments.end())
        {
            Reader raw = readerOf(session.regions.at(destination).mobile);
            Regiment attackers{};
            if (readRegiment(&raw, &attackers, &game->catalogue) && (attackers.detachmentCount != 0) &&
                announceAttack(game, static_cast<int>(defender - regiments.begin()), attackers))
            {
                return true;
            }

            break;
        }

        if (destination == 1)
        {
            session.flags |= session_flag::defence;
            campaign_view::playScene(game, "video/Scene18.smk");
            endSession(game);
            return true;
        }
    }

    for (auto & region : session.regions)
    {
        if (!region.mobile.empty())
        {
            region.mobileKind = strategic_map_rules::guard;
        }
    }

    session.substep = 0;
    session.flags &= ~session_flag::defence;
    return false;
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

    // Rejected duplicates still consume a random draw.
    while (true)
    {
        const int choice = drawAt(&game->random, "one_scene:1") % static_cast<int>(scenes.size());
        const uint32_t bit = binary::bit(firstSceneBit + choice);

        if ((seen & bit) == 0U)
        {
            seen |= bit;
            campaign_view::playScene(game, scenes.at(choice));
            return;
        }
    }
}

void finishIncome(Game * game, bool cursor, Session * session, StrategicMap * strategicMap)
{
    for (auto & company : session->transferList.records)
    {
        company.bytes.at(company.header + regiment_record::companyBytes - 1) = UINT8_MAX;
    }

    for (unsigned i = 0; i < session->transferDetachments.count; i++)
    {
        session->transferDetachments.records.at(i).at(transfer_record::region) = UINT8_MAX;
    }

    /* Record the scene choice even when cinematic playback is disabled. */
    if ((session->campaignTurn < strategic_map_rules::firstCinematicTurn) ||
        (session->campaignTurn > strategic_map_rules::lastCinematicTurn))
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
        campaign_view::playScene(game, orders.at(session->campaignTurn - strategic_map_rules::firstCinematicTurn));

        if ((session->campaignTurn == strategic_map_rules::siegeTurn) && reserveAttack(game))
        {
            return;
        }
    }

    if ((session->campaignTurn > strategic_map_rules::siegeTurn) && mobileOrders(game))
    {
        return;
    }

    loadBriefing(game);
    const int hit = cursor ? controlAt(strategicMap, game->x, game->y) : strategicMap->hover;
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

void nextCampaignTurn(Game * game, bool cursor)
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

    if ((session->campaignTurn == UINT8_MAX) || (session->resourcePoints < -income) ||
        ((income > 0) && (session->resourcePoints > INT_MAX - income)))
    {
        return;
    }

    session->campaignTurn++;
    strategicMap->renewed = true;

    for (int i = 0; i < session->campaignRegimentCount; i++)
    {
        session->campaignRegiments.at(i).actions = 1;
    }

    selectCampaignRegiment(session, 0);
    strategicMap->back_enabled = false;
    shade(session);
    strategicMap->previousResourcePoints = session->resourcePoints;
    session->resourcePoints += income;

    finishIncome(game, cursor, session, strategicMap);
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
    const int lists = static_cast<int>(!(session->transferDetachments.count == 0U)) +
                      (2 * static_cast<int>(!session->transferList.records.empty()));

    if (lists == 0)
    {
        beginAttack(game, region);
        return;
    }

    if (!message(resource(strategicMap->strings.asFile(), "StratMapStr"),
                 strategic_map_rules::reserveMessage + lists,
                 session->view.caption.data(),
                 sizeof session->view.caption))
    {
        return;
    }

    campaign_view::offerOrders(game, strategicMap, region);
}

void boundStrategicMap(StrategicMap * strategicMap)
{
    strategicMap->x = std::min(strategicMap->x, 0);

    strategicMap->x = std::max(strategicMap->x, canvas::width - strategicMap->width);

    strategicMap->y = std::min(strategicMap->y, 0);

    strategicMap->y = std::max(strategicMap->y, strategic_map_layout::viewHeight - strategicMap->height);
}

// Centre on the original marker coordinates even at middle zoom.
void centreCampaignRegiment(Session * session)
{
    StrategicMap * strategicMap = session->strategicMap.get();
    const Region * home = &session->regions.at(session->armies.front().roster.region);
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
    CampaignRegiment * campaignRegiment = &session->campaignRegiments.at(session->campaignRegimentIndex);

    for (int i = 0; i < session->campaignRegimentCount; i++)
    {
        if (std::cmp_not_equal(strategicMap->marker_order.at(i), session->campaignRegimentIndex))
        {
            continue;
        }

        memmove(&strategicMap->marker_order.at(i),
                std::span{strategicMap->marker_order}.subspan(i + 1).data(),
                session->campaignRegimentCount - i - 1);
        strategicMap->marker_order.at(session->campaignRegimentCount - 1) = session->campaignRegimentIndex;
        break;
    }

    campaignRegiment->roster.region = session->armies.front().roster.region = region;
    campaignRegiment->actions = strategicMap->actions = 0;
    centreCampaignRegiment(session);
}

} // namespace

namespace
{

bool handleAttackPrompt(Game * game, Input input, const Session * session)
{
    if ((game->screen == Screen::StrategicMapAttack) || (game->screen == Screen::StrategicMapDone))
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

        const bool accept =
            ((input.type == EventType::Key) && ((input.key == key_code::enter) || ((game->screen == Screen::StrategicMapDone) &&
                                                                                   (input.key == key_code::escape)))) ||
            ((input.type == EventType::Up) && inside && (game->pressed != 0));

        if ((input.type == EventType::Up) || accept)
        {
            game->pressed = 0;
        }

        if (accept && (game->screen == Screen::StrategicMapDone))
        {
            game->screen = Screen::StrategicMap;
        }
        else if (accept && !attackRegion(game, session->enemyRegion))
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
        game->cursor_moved = false;
        endSession(game);
    }
    else if (accept)
    {
        nextCampaignTurn(game, input.type == EventType::Up);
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
            id = strategic_map_rules::previousCampaignRegiment;
            break;

        case 'n':
            id = strategic_map_rules::nextCampaignRegiment;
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
            campaign_view::confirmExit(game);
            return true;

        default:
            break;
    }

    return false;
}

void canFocusControl(const Session * session, StrategicMap * strategicMap, int hit)
{
    if ((hit != 0) && (hit != strategic_map_rules::mapControl) &&
        ((hit != strategic_map_rules::previousCampaignRegiment) || (session->campaignRegimentIndex != 0)) &&
        ((hit != strategic_map_rules::nextCampaignRegiment) ||
         (session->campaignRegimentIndex + 1 < session->campaignRegimentCount)))
    {
        strategicMap->focus = hit;
    }
}

bool handleMapCursor(Game * game, Input input, Session * session, StrategicMap * strategicMap)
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
        selectCampaignRegiment(session, index);
        strategicMap->back_enabled = index != 0;
        centreCampaignRegiment(session);
        return true;
    }

    const Region * home = &session->regions.at(session->armies.front().roster.region);

    for (int j = 0; j < board::directions; j++)
    {
        if (home->neighbours.at(j) != region)
        {
            continue;
        }

        if (strategicMap->actions == 0)
        {
            if (!message(resource(strategicMap->strings.asFile(), "StratMapStr"),
                         strategic_map_rules::attackMessage,
                         session->view.caption.data(),
                         sizeof session->view.caption) ||
                !campaign_view::prepareNotice(game))
            {
                return true;
            }

            game->focus = game->pressed = 0;
            game->screen = Screen::StrategicMapDone;
        }
        else if ((session->regions.at(region).enemy.companies != 0U) || (!session->regions.at(region).mobile.empty()))
        {
            if (session->armies.front().cards.front() != nullptr)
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

bool navigateCampaignRegiments(Game * game, Session * session, StrategicMap * strategicMap, int id)
{
    if ((id == strategic_map_rules::previousCampaignRegiment) || (id == strategic_map_rules::nextCampaignRegiment))
    {
        const int index = session->campaignRegimentIndex + (id == 101 ? 1 : -1);

        if ((index < 0) || (index >= session->campaignRegimentCount))
        {
            return true;
        }

        selectCampaignRegiment(session, index);
        strategicMap->back_enabled = index != 0;
        strategicMap->focus =
            (strategicMap->hover != 0) && (strategicMap->hover != strategic_map_rules::mapControl) ? strategicMap->hover : id;
        centreCampaignRegiment(session);
        return true;
    }

    if ((id >= strategic_map_rules::firstCompany) && (id < strategic_map_rules::pastCompanies))
    {
        if ((session->armies.front().roster.mask & binary::bit(id - strategic_map_rules::firstCompany)) != 0)
        {
            campaign_view::openCompany(game, id - strategic_map_rules::firstCompany);
        }

        return true;
    }

    return false;
}

void dispatchStrategicMapCommand(Game * game, StrategicMap * strategicMap, int id)
{
    if (id == strategic_map_rules::options)
    {
        campaign_view::openOptions(game);
        return;
    }

    if (id == strategic_map_rules::codexButton)
    {
        campaign_view::openCodex(game);
        return;
    }

    if ((id != 0) && (id != strategic_map_rules::mapControl))
    {
        strategicMap->focus = id;
    }

    if ((id == strategic_map_rules::save) || (id == strategic_map_rules::load))
    {
        campaign_view::openSaveSlots(game, id == strategic_map_rules::save);
    }

    if (id == strategic_map_rules::quit)
    {
        campaign_view::confirmCampaignTurn(game);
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
            if (handleMapCursor(game, input, session, strategicMap))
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

    if (navigateCampaignRegiments(game, session, strategicMap, id))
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
        session.view.edgeTicks = 0;
        return;
    }

    if (session.view.edgeTicks > dwellTicks)
    {
        const int speed = 7 + ((session.view.edgeTicks - dwellTicks) / speedInterval);
        view.x -= horizontal * speed;
        view.y -= vertical * speed;
        boundStrategicMap(&view);
    }

    session.view.edgeTicks = std::min(session.view.edgeTicks + 1, maximumTicks);
}

void handleStrategicMapInput(Game * game, Input input)
{
    Session * session = &game->session;
    StrategicMap * strategicMap = session->strategicMap.get();

    if (input.type == EventType::Quit)
    {
        endSession(game);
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
