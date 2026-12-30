#include "ui/quick_battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/weapon_slots.hpp"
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
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <span>
#include <utility>

namespace quick_battle_layout
{

constexpr int companyCommanderBytes = 73;
constexpr unsigned orkMask = 0x0f000000U;
constexpr unsigned imperialMask = 0x00ff0000U;
constexpr int mapBytes = 28;
constexpr int armyButtons = 9;
constexpr int pathBytes = 32;
constexpr int mapCount = 35;
constexpr int lastDetachmentSlot = 15;
constexpr int iconSide = 20;
constexpr int buttonType = 7;
constexpr int previous = 100;
constexpr int next = 101;
constexpr int transferScreen = 223;
constexpr int inset = 10;
constexpr int rankBytes = 32;
constexpr int selected = 0x1800;
constexpr int rowInset = 5;
constexpr int badgeOffset = 30;
constexpr int classSplit = 6;
constexpr int classCount = 10;
constexpr int badgeStep = 10;
constexpr int categoryCount = 8;
constexpr unsigned firstCategory = 0x10000U;
constexpr int missingBadge = 255;
constexpr unsigned badgeMask = 7U;
constexpr int lastBadge = 7;
constexpr unsigned rankFlag = 16U;
constexpr int rankBadge = 5;
constexpr int secondaryMask = 15;
constexpr int panelX = 360;
constexpr int panelY = 125;
constexpr int panelWidth = 180;
constexpr int panelHeight = 140;
constexpr int fillX = 361;
constexpr int fillY = 126;
constexpr int fillWidth = 178;
constexpr int fillHeight = 138;
constexpr int title = 10003;
constexpr int panelCentre = 450;
constexpr int titleY = 127;
constexpr int mainGridX = 372;
constexpr int mainGridY = 149;
constexpr int mainPitch = 51;
constexpr int sideGridX = 485;
constexpr int sideGridY = 174;
constexpr int sidePitch = 21;
constexpr int mainSlotX = 373;
constexpr int mainSlotY = 150;
constexpr int sideSlotX = 486;
constexpr int sideSlotY = 175;
constexpr int sideTitle = 10005;
constexpr int sideCentre = 506;
constexpr int sideBottom = 173;
constexpr int rankCost = 50;
constexpr int footerY = 262;
constexpr int nameX = 104;
constexpr int rankTop = 6;
constexpr int namedOffset = 19;
constexpr int unnamedOffset = 16;
constexpr int iconBytes = 800;
constexpr int secondIcon = 30;
constexpr int iconTop = 54;
constexpr int firstIcon = 5;
constexpr int squadMemberPitch = 24;
constexpr int titleOffset = 8;
constexpr int regimentY = 30;
constexpr int detailTop = 60;
constexpr int previewLeft = 250;
constexpr int previewTop = 248;
constexpr int previewSide = 140;
constexpr int empty = 901;
constexpr int serialLimit = 254;
constexpr int noSpace = 902;
constexpr int incompatibleNationality = 903;
constexpr int wrongClass = 904;
constexpr int regimentMessage = 203;
constexpr unsigned edited = 8U;
constexpr int resourcePointsThreshold = 50;
constexpr int emptyArmy = 131;
constexpr int unspentResourcePoints = 910;
constexpr int strikeCraftOnly = 911;
constexpr int emptyRegiment = 913;
constexpr int tooLargeForRelief = 915;

} // namespace quick_battle_layout

namespace
{

constexpr int previewSide = 140;
constexpr size_t previewPixels = static_cast<size_t>(previewSide) * previewSide;

bool mapPreview(const Game * game, QuickBattleSetup * quickBattleSetup, int index)
{
    std::array<char, game_limits::labelBytes> path{};
    text::write(path, "mpp/%s", quickBattleSetup->rows.at(index).name.data());
    Asset asset;

    if (!readAsset(game->root, path.data(), &asset))
    {
        return false;
    }

    constexpr size_t trailer = 33;
    constexpr size_t bytes = (sizeof(uint16_t) * previewPixels) + trailer;
    const bool ok = asset.size >= bytes;

    if (ok)
    {
        Reader reader = {.p = std::span{asset.bytes, asset.size}.last(bytes).data(), .left = bytes, .failed = false};

        for (auto & pixel : quickBattleSetup->preview.view())
        {
            pixel = colour565(word(&reader));
        }
    }

    asset = {};
    return ok;
}

bool mapControls(const Game * game, QuickBattleSetup * quickBattleSetup)
{
    Asset resourceFile;
    const bool ok =
        readAsset(game->root, "map34.res", &resourceFile) && readControls(quickBattleSetup->maps.data(),
                                                                          &quickBattleSetup->picker,
                                                                          game->root,
                                                                          resource(resourceFile.asFile(), "LoadMapGame"),
                                                                          4);
    resourceFile = {};
    return ok;
}

} // namespace

bool openMaps(Game * game)
{
    int player = 0;

    while ((player < 4) && ((game->setup.armyType.at(player) == 2) || (game->setup.computer.at(player) != 0)))
    {
        player++;
    }

    if (player == 4)
    {
        return false;
    }

    decltype(game->quickBattleSetup) pending{new (std::nothrow) QuickBattleSetup{}};
    auto * quickBattleSetup = pending.get();

    if (quickBattleSetup == nullptr)
    {
        return false;
    }

    quickBattleSetup->player = player;
    quickBattleSetup->preview.width = quickBattleSetup->preview.height = previewSide;
    quickBattleSetup->preview.frames = 1;

    if (!quickBattleSetup->preview.allocate(previewPixels) || !mapControls(game, quickBattleSetup) ||
        !listMaps(game->root, quickBattleSetup->rows))
    {
        return false;
    }

    quickBattleSetup->count = static_cast<int>(quickBattleSetup->rows.size());

    if (!mapPreview(game, quickBattleSetup, 0))
    {
        return false;
    }

    fitPanel(&quickBattleSetup->picker);
    quickBattleSetup->focus = quick_battle_ui::mapList;
    game->setup.browse.cancel();
    game->setup.update.cancel();
    game->quickBattleSetup = std::move(pending);
    game->session.viewer = 0;
    game->screen = Screen::MapPicker;
    return true;
}

namespace
{

// The data marks a few Ork names as taken. Only the first session honours that.
void reserveNames(Session & session, Reader detachmentCommanderPool, bool firstSession)
{
    constexpr uint32_t taken = 0x80000000U;

    for (uint8_t & used : session.usedNames.view())
    {
        used = static_cast<uint8_t>(firstSession && ((dword(&detachmentCommanderPool) & taken) != 0U));
        take(&detachmentCommanderPool, record_size::titleBytes);
    }
}

bool loadNames(Game * game, QuickBattleSetup * quickBattleSetup)
{
    if (!readAsset(game->root, "dat/dtchldr.dat", &quickBattleSetup->pool))
    {
        return false;
    }

    quickBattleSetup->detachmentCommanderPool =
        Reader{.p = quickBattleSetup->pool.bytes, .left = quickBattleSetup->pool.size, .failed = false};
    const size_t count = dword(&quickBattleSetup->detachmentCommanderPool);

    if ((count == 0U) || (count * quick_battle_layout::mapBytes != quickBattleSetup->detachmentCommanderPool.left))
    {
        return false;
    }

    auto & session = game->session;

    if (session.viewer == firstHuman(session))
    {
        session.usedNames.allocate(count);
        reserveNames(session, quickBattleSetup->detachmentCommanderPool, game->sessions_begun == 1);
    }

    return static_cast<bool>(session.usedNames);
}

bool loadCompanyCommanders(Game * game, QuickBattleSetup * quickBattleSetup, bool ork)
{
    Asset asset;

    if (!readAsset(game->root, "dat/cmpldr.dat", &asset))
    {
        return false;
    }

    Reader reader = {.p = asset.bytes, .left = asset.size, .failed = false};
    const size_t count = dword(&reader);

    if ((count != 0U) && (count * quick_battle_layout::companyCommanderBytes == reader.left))
    {
        quickBattleSetup->companyCommanders.allocate(count);
    }

    for (size_t i = 0; quickBattleSetup->companyCommanders && (i < count); i++)
    {
        CompanyCommander companyCommander = {};
        memcpy(companyCommander.name.data(), take(&reader, record_size::titleBytes), record_size::titleBytes);
        companyCommander.rank = binary::signExtend(byte(&reader));

        for (int j = 0; j < 4; j++)
        {
            companyCommander.nationality.at(j) = dword(&reader);
        }

        for (int j = 0; j < 4; j++)
        {
            companyCommander.category.at(j) = dword(&reader);
        }

        for (int j = 0; j < 4; j++)
        {
            companyCommander.package.at(j) = findDetachmentCard(&game->catalogue, binary::signedDword(&reader));

            if (companyCommander.package.at(j) != nullptr)
            {
                companyCommander.cost += companyCommander.package.at(j)->cost;
            }
        }

        if ((companyCommander.nationality.front() & (ork ? quick_battle_layout::orkMask : quick_battle_layout::imperialMask)) ==
            0U)
        {
            continue;
        }

        if ((companyCommander.package.front() == nullptr) || (companyCommander.package.at(1) == nullptr) ||
            (companyCommander.package.at(2) == nullptr) || (companyCommander.package.at(3) == nullptr))
        {
            continue;
        }

        quickBattleSetup->companyCommanders.at(quickBattleSetup->total++) = companyCommander;
    }

    return (quickBattleSetup->total != 0) && loadNames(game, quickBattleSetup);
}

int controlHit(Game * game, Input input);

bool openArmy(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    const char * root = game->root;
    const bool ork = game->setup.armyType.at(quickBattleSetup->player) == 1;
    Rect bounds{};

    if (!readAsset(root, "spmarine.res", &quickBattleSetup->resources) || !loadWallpaper(*game, ork) ||
        !readAsset(root, "globstr.res", &quickBattleSetup->global) || !readAsset(root, "char77.fnt", &game->setup.small_font) ||
        (game->setup.small_font.size < 4) ||
        !readControls(quickBattleSetup->army.data(),
                      &bounds,
                      root,
                      resource(quickBattleSetup->resources.asFile(), ork ? "OrkRegScrn" : "ImpRegScrn"),
                      quick_battle_layout::armyButtons) ||
        !readControls(quickBattleSetup->companyCommanderControls.data(),
                      &quickBattleSetup->chooser,
                      root,
                      resource(quickBattleSetup->resources.asFile(), "CmpLdr"),
                      3) ||
        !imageLoad(root, ork ? "tga/orback.tga" : "tga/irback.tga", &quickBattleSetup->background, true) ||
        !imageLoad(root, ork ? "bin/okreghdr.img" : "bin/ipreghdr.img", &quickBattleSetup->header, false) ||
        !imageLoad(root, ork ? "bin/okcmpbox.img" : "bin/ipcmpbox.img", &quickBattleSetup->box, false) ||
        !imageLoad(root, "bin/genicons.img", &quickBattleSetup->badges, false) ||
        !loadCompanyCommanders(game, quickBattleSetup, ork))
    {
        return false;
    }

    for (int i = 0; i < 4; i++)
    {
        std::array<char, quick_battle_layout::pathBytes> path{};
        text::write(path, "bin/%sblkcmp%d.img", ork ? "o" : "", i + 1);

        if (!imageLoad(root, path.data(), &quickBattleSetup->blank.at(i), false))
        {
            return false;
        }
    }

    quickBattleSetup->strings = resource(quickBattleSetup->global.asFile(), "Strings");
    fitPanel(&quickBattleSetup->chooser);
    game->session.armyType = army_type::imperial + static_cast<int>(ork);
    game->session.resourcePoints = game->setup.resourcePoints.at(quickBattleSetup->player);
    quickBattleSetup->focus = quick_battle_ui::add;
    game->screen = Screen::Army;
    const Input hover{.type = EventType::Move, .x = game->x, .y = game->y};

    if (quickBattleSetup->companyScreen.transferScreen.count != 0)
    {
        transferScreenInput(game, hover);
    }
    else
    {
        controlHit(game, hover);
    }

    return true;
}

} // namespace

void selectRosterCompany(Game * game, int companySlot)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    quickBattleSetup->companySlot = companySlot;
    quickBattleSetup->companies.at(companySlot).current = 0;
    Session * session = &game->session;

    if (session->strategicMap)
    {
        session->armies.front().roster.currentCompany = companySlot;
        session->armies.front().roster.currentDetachmentSlot.at(companySlot) = 0;
        session->armies.front().roster.resourcePoints = game->setup.resourcePoints.front();

        for (int i = 0; (i < board::detachmentSlots) && (session->armies.front().cards.at(i) != nullptr); i++)
        {
            if (std::cmp_equal(session->armies.front().company.at(i), companySlot) &&
                std::cmp_less(session->armies.front().roster.strength.at(i), session->armies.front().cards.at(i)->count))
            {
                session->armies.front().roster.hasMissingUnits.at(i) = 1;
            }
        }
    }
}

void transfer_list::importCompanyCommander(QuickBattleSetup & quickBattleSetup, const RegimentRoster & army, int companySlot)
{
    CompanyCommander & companyCommander = quickBattleSetup.imported.at(companySlot);
    Reader fields = {
        .p = army.companyCommander.at(companySlot).data(),
        .left = sizeof army.companyCommander.at(companySlot),
        .failed = false,
    };
    memcpy(companyCommander.name.data(), take(&fields, record_size::titleBytes), record_size::titleBytes);
    companyCommander.rank = binary::signExtend(byte(&fields));

    for (auto & nationality : companyCommander.nationality)
    {
        nationality = dword(&fields);
    }

    for (auto & category : companyCommander.category)
    {
        category = dword(&fields);
    }

    quickBattleSetup.companies.at(companySlot).companyCommander = &companyCommander;
    quickBattleSetup.companies.at(companySlot).assigned = army.nextSerial.at(companySlot) - 1;
}

namespace
{

// Rebuild the editor from the compact battle list, preserving gaps in each company's detachment slots.
void importRegiment(QuickBattleSetup & quickBattleSetup, const Session & session)
{
    const auto & army = session.armies.front().roster;
    quickBattleSetup.companies = {};
    quickBattleSetup.companySlot = army.currentCompany;

    for (int i = 0; i < 4; i++)
    {
        if ((army.mask & binary::bit(i)) != 0U)
        {
            transfer_list::importCompanyCommander(quickBattleSetup, army, i);
        }
    }

    for (int i = 0; (i < board::detachmentSlots) && (session.armies.front().cards.at(i) != nullptr); i++)
    {
        auto & company = quickBattleSetup.companies.at(session.armies.front().company.at(i));
        const int detachmentSlot = session.armies.front().detachmentSlots.at(i) - 1;
        company.cards.at(detachmentSlot) = session.armies.front().cards.at(i);
        company.serial.at(detachmentSlot) = army.serial.at(i);
        company.detachmentCommanders.at(detachmentSlot) = army.detachmentCommanders.at(i);
    }
}

void commitRegiment(Session & session)
{
    auto & campaignRegiment = session.campaignRegiments.at(session.campaignRegimentIndex);
    campaignRegiment.roster = session.armies.front().roster;
    campaignRegiment.companies = session.armies.front().companies;
    campaignRegiment.cards = session.armies.front().cards;
    campaignRegiment.company = session.armies.front().company;
    campaignRegiment.detachmentSlots = session.armies.front().detachmentSlots;
}

} // namespace

bool editCompany(Game * game, int index)
{
    const Session * session = &game->session;
    const RegimentRoster * army = &session->armies.front().roster;

    if (game->quickBattleSetup || (static_cast<unsigned>(index) >= 4) || ((army->mask & binary::bit(index)) == 0))
    {
        return false;
    }

    game->quickBattleSetup.reset(new (std::nothrow) QuickBattleSetup{});
    auto * quickBattleSetup = game->quickBattleSetup.get();
    game->setup.resourcePoints.front() = session->resourcePoints;

    if ((quickBattleSetup != nullptr) && mapControls(game, quickBattleSetup) &&
        imageLoad(game->root, "bin/scroll.img", &game->setup.scroll, false) && openArmy(game))
    {
        importRegiment(*quickBattleSetup, *session);
        quickBattleSetup->companySlot = index;
        openCompanyScreen(game);

        if (game->screen == Screen::CompanyScreen)
        {
            return true;
        }
    }

    closeQuickBattle(game);
    freeSetup(&game->setup);
    game->screen = Screen::StrategicMap;
    return false;
}

/* Keep the strategic vectors in company and detachment slot order. */
int insertCard(Game * game, const Company * c, int detachmentSlot)
{
    Session * session = &game->session;
    RegimentRoster * army = &session->armies.front().roster;
    const int company = game->quickBattleSetup->companySlot;
    int i = 0;

    while ((i < board::detachmentSlots) && (session->armies.front().cards.at(i) != nullptr) &&
           (std::cmp_less(session->armies.front().company.at(i), company) ||
            (std::cmp_equal(session->armies.front().company.at(i), company) &&
             (session->armies.front().detachmentSlots.at(i) <= detachmentSlot))))
    {
        i++;
    }

    if ((i == board::detachmentSlots) || (session->armies.front().cards.at(quick_battle_layout::lastDetachmentSlot) != nullptr))
    {
        return -1;
    }

    for (int j = quick_battle_layout::lastDetachmentSlot; j > i; j--)
    {
        moveCard(session, j, j - 1);
    }

    const DetachmentCard * card = c->cards.at(detachmentSlot);
    session->armies.front().cards.at(i) = card;
    session->armies.front().company.at(i) = company;
    session->armies.front().detachmentSlots.at(i) = detachmentSlot + 1;
    army->status.at(i) = 0;
    army->experience.at(i) = card->experience;
    army->serial.at(i) = c->serial.at(detachmentSlot);
    army->strength.at(i) = card->count;
    army->hasMissingUnits.at(i) = 0U;
    army->live.at(i) = regiment_record::liveUnits(card->count);
    army->tail.at(i) = 0;
    memcpy(army->detachmentCommanders.at(i).data(),
           c->detachmentCommanders.at(detachmentSlot).data(),
           sizeof army->detachmentCommanders.at(i));
    army->nextSerial.at(company) = c->assigned + 1;
    army->currentDetachmentSlot.at(company) = detachmentSlot;
    army->resourcePoints = game->setup.resourcePoints.front();
    return i;
}

/* Every human after the first inherits the map and the armies deployed so far. The setup
   screen's data is gone by then. */
bool editArmy(Game & game, int armyIndex)
{
    auto & session = game.session;
    auto & setup = game.setup;
    const Army & army = session.armies.at(armyIndex);
    session.deploy_timer.cancel();
    session.corner_map_timer.cancel();
    session.viewer = armyIndex;
    setup.armyType.at(armyIndex) = army.armyType - army_type::imperial;
    setup.resourcePoints.at(armyIndex) = army.resourcePoints;
    setup.scenario = session.scenario;
    game.pressed = game.focus = 0;

    if (!game.quickBattleSetup)
    {
        game.quickBattleSetup.reset(new (std::nothrow) QuickBattleSetup{});

        if (!game.quickBattleSetup || !mapControls(&game, game.quickBattleSetup.get()) ||
            !imageLoad(game.root, "bin/scroll.img", &setup.scroll, false))
        {
            return false;
        }
    }

    game.quickBattleSetup->player = armyIndex;
    return openArmy(&game);
}

void centre(Game * game, File font, const char * text, int x, int y, int ink)
{
    paintText(&game->surface, font, text, x - (textWidth(font, text) / 2), y, ink);
}

void icon(Game * game, Image sheet, uint32_t index, int x, int y)
{
    if (sheet.width != quick_battle_layout::iconSide)
    {
        return;
    }

    sheet.frames = sheet.height / quick_battle_layout::iconSide;
    sheet.height = quick_battle_layout::iconSide;

    if (std::cmp_less(index, sheet.frames))
    {
        blit(&game->surface, &sheet, static_cast<int>(index), x, y, true);
    }
}

namespace
{

constexpr int mapPitch = 13;
constexpr int companyCommanderPitch = 20;
constexpr int scrollWidth = 18;
constexpr int affirmative = 13;
constexpr int negative = affirmative + 1;

void controls(Game * game, std::span<const OptionControl> items, bool active)
{
    auto const * quickBattleSetup = game->quickBattleSetup.get();

    for (const auto & item : items)
    {
        const OptionControl * c = &item;

        if (c->type != quick_battle_layout::buttonType)
        {
            continue;
        }

        int frame = 0;

        if (active)
        {
            frame = game->pressed == c->id ? 2 : static_cast<int>(quickBattleSetup->focus == c->id);
        }

        const auto & session = game->session;
        if (((c->id == quick_battle_layout::previous) && (!session.strategicMap || (session.campaignRegimentIndex == 0))) ||
            ((c->id == quick_battle_layout::next) &&
             (!session.strategicMap || (session.campaignRegimentIndex + 1 >= session.campaignRegimentCount))) ||
            ((c->id == quick_battle_layout::transferScreen) && (!session.strategicMap || session.transferList.records.empty())))
        {
            frame = 3;
        }

        blit(&game->surface, &c->art, frame, c->rect.x, c->rect.y, true);
    }
}

bool drawListRow(const Game * game,
                 bool maps,
                 Rect rect,
                 QuickBattleSetup * quickBattleSetup,
                 Surface * surface,
                 int pitch,
                 int i)
{
    const bool selected = i == quickBattleSetup->index;
    const int y = rect.y + ((i - quickBattleSetup->first) * pitch);
    const int w = rect.w - 18;

    if (maps)
    {
        fill(
            surface, Rect{.x = rect.x, .y = y, .w = w, .h = pitch}, selected ? quick_battle_ui::light : quick_battle_ui::paper);
        paintText(surface,
                  game->font.asFile(),
                  quickBattleSetup->rows.at(i).label.data(),
                  rect.x + quick_battle_layout::inset,
                  y,
                  selected ? quick_battle_ui::paper : quick_battle_ui::light);
    }
    else
    {
        const CompanyCommander * companyCommander = &quickBattleSetup->companyCommanders.at(i);
        std::array<char, quick_battle_layout::rankBytes> rank{};
        std::array<char, game_limits::labelBytes> label{};
        const int key = (game->session.armyType == army_type::ork ? 2010 : 2000) +
                        (companyCommander->rank >= 8 ? 4 : companyCommander->rank / 2);

        if (!message(quickBattleSetup->strings, key, rank.data(), sizeof rank))
        {
            return true;
        }

        text::write(label, "%s %s", rank.data(), companyCommander->name.data());
        const int availableInk = selected ? quick_battle_ui::highlight : quick_battle_ui::dim;
        const int ink = companyCommander->rank * 50 > game->session.resourcePoints ? 0x3000 : availableInk;
        fill(surface,
             Rect{.x = rect.x, .y = y, .w = w, .h = pitch},
             selected ? quick_battle_layout::selected : quick_battle_ui::paper);
        fill(surface, Rect{.x = rect.x, .y = y, .w = w, .h = 1}, ink);
        fill(surface, Rect{.x = rect.x, .y = y + pitch - 1, .w = w, .h = 1}, ink);
        paintText(surface, game->font.asFile(), label.data(), rect.x + 4, y + quick_battle_layout::rowInset, ink);
    }

    return false;
}

void drawList(Game * game, Rect rect, bool maps)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Surface * surface = &game->surface;
    const bool focus = (quickBattleSetup->focus == (maps ? quick_battle_ui::mapList : quick_battle_ui::companyCommanders)) &&
                       (game->screen != Screen::Package);
    const int pitch = maps ? mapPitch : companyCommanderPitch;
    const int count = maps ? quickBattleSetup->count : quickBattleSetup->total;
    rect.h -= rect.h % pitch;
    bevel(surface, rect, 1, focus);
    fill(surface, rect, quick_battle_ui::paper);

    for (int i = quickBattleSetup->first; (i < count) && (i < quickBattleSetup->first + (rect.h / pitch)); i++)
    {
        if (drawListRow(game, maps, rect, quickBattleSetup, surface, pitch, i))
        {
            continue;
        }
    }

    const Rect bar = scroll_bar::listBar(rect);
    bevel(surface, bar, 1, focus);
    scroll_bar::draw(*game, game->setup.scroll, bar, quickBattleSetup->index, count, focus);
}

void grid(Surface * surface, int x, int y, int pitch)
{
    for (int i = 0; i <= 2; i++)
    {
        fill(surface, Rect{.x = x + (pitch * i), .y = y, .w = 1, .h = (2 * pitch) + 1}, quick_battle_ui::highlight);
        fill(surface, Rect{.x = x, .y = y + (pitch * i), .w = (2 * pitch) + 1, .h = 1}, quick_battle_ui::highlight);
    }
}

void drawBadge(Game * game, int x, int y, unsigned primary, unsigned secondary, int badge)
{
    if (badge >= 0)
    {
        icon(game, game->card_icons.asImage(), badge, x + quick_battle_layout::badgeOffset, y);
    }
    else
    {
        static constexpr std::array<unsigned, 10> masks = {{1, 2, 4, 32, 8, 64, 4, 2, 1, 8}};
        static constexpr std::array<int, 10> icons = {{1, 2, 3, 6, -2, -1, 10, 9, 8, -8}};
        int delta = 0;

        for (int i = (primary != 0U) ? 0 : quick_battle_layout::classSplit;
             i < ((primary != 0U) ? quick_battle_layout::classSplit : quick_battle_layout::classCount);
             i++)
        {
            if ((((primary != 0U) ? primary : secondary) & masks.at(i)) == 0U)
            {
                continue;
            }

            const int k = icons.at(i);
            icon(game,
                 (k < 0 ? game->quickBattleSetup->badges : game->card_icons).asImage(),
                 k < 0 ? -1 - k : k,
                 x + quick_battle_layout::badgeOffset + delta,
                 y + delta);
            delta += quick_battle_layout::badgeStep;
        }
    }
}

void badges(Game * game, const CompanyCommander * companyCommander, int detachmentSlot, int x, int y)
{
    const uint32_t category = companyCommander->category.at(detachmentSlot);
    const uint32_t nationality = companyCommander->nationality.at(detachmentSlot) >> 16U;

    if (category == UINT32_MAX)
    {
        fill(&game->surface,
             Rect{.x = x, .y = y, .w = quick_battle_layout::iconSide, .h = quick_battle_layout::iconSide},
             quick_battle_ui::paper);
        centre(game, game->font.asFile(), "*", x + quick_battle_layout::badgeStep, y + 4, quick_battle_ui::light);
    }
    else
    {
        int delta = 0;

        for (int i = 0; i < quick_battle_layout::categoryCount; i++)
        {
            if ((category & (quick_battle_layout::firstCategory << static_cast<unsigned>(i))) == 0U)
            {
                continue;
            }

            icon(game, game->quickBattleSetup->badges.asImage(), i, x + delta, y + delta);
            delta += quick_battle_layout::badgeStep;
        }
    }

    const unsigned primary = nationality & 255U;
    const unsigned secondary = (nationality >> 8U) & 15U;
    int badge = -1;

    if ((primary == quick_battle_layout::missingBadge) || ((primary == 0U) && (secondary == 0U)))
    {
        badge = 0;
    }
    else if ((primary & quick_battle_layout::badgeMask) == quick_battle_layout::lastBadge)
    {
        badge = 4;
    }
    else if ((primary & quick_battle_layout::rankFlag) != 0U)
    {
        badge = quick_battle_layout::rankBadge;
    }
    else if ((primary == 0U) && (secondary == quick_battle_layout::secondaryMask))
    {
        badge = quick_battle_layout::lastBadge;
    }

    drawBadge(game, x, y, primary, secondary, badge);
}

void companyCommanderPreview(Game * game)
{
    auto const * quickBattleSetup = game->quickBattleSetup.get();
    Surface * surface = &game->surface;
    const CompanyCommander * companyCommander = &quickBattleSetup->companyCommanders.at(quickBattleSetup->index);
    const File font = game->setup.small_font.asFile();
    fill(surface,
         Rect{
             .x = quick_battle_layout::panelX,
             .y = quick_battle_layout::panelY,
             .w = quick_battle_layout::panelWidth,
             .h = quick_battle_layout::panelHeight,
         },
         quick_battle_ui::highlight);
    fill(surface,
         Rect{
             .x = quick_battle_layout::fillX,
             .y = quick_battle_layout::fillY,
             .w = quick_battle_layout::fillWidth,
             .h = quick_battle_layout::fillHeight,
         },
         quick_battle_layout::selected);
    std::array<char, game_limits::labelBytes> text{};

    if (message(quickBattleSetup->strings, quick_battle_layout::title, text.data(), sizeof text))
    {
        centre(game, font, text.data(), quick_battle_layout::panelCentre, quick_battle_layout::titleY, quick_battle_ui::light);
    }

    grid(surface, quick_battle_layout::mainGridX, quick_battle_layout::mainGridY, quick_battle_layout::mainPitch);
    grid(surface, quick_battle_layout::sideGridX, quick_battle_layout::sideGridY, quick_battle_layout::sidePitch);

    for (int i = 0; i < 4; i++)
    {
        badges(game,
               companyCommander,
               i,
               quick_battle_layout::mainSlotX + (quick_battle_layout::mainPitch * (i / 2)),
               quick_battle_layout::mainSlotY + (quick_battle_layout::mainPitch * (i % 2)));
        const UnitType * unitType = companyCommander->package.at(i)->unitTypes.front();
        icon(game,
             game->unit_icons.asImage(),
             (unitType != nullptr) ? art::iconIndex(unitType->icon) : 0,
             quick_battle_layout::sideSlotX + (quick_battle_layout::sidePitch * (i / 2)),
             quick_battle_layout::sideSlotY + (quick_battle_layout::sidePitch * (i % 2)));
    }

    if (message(quickBattleSetup->strings, quick_battle_layout::sideTitle, text.data(), sizeof text))
    {
        centre(game,
               font,
               text.data(),
               quick_battle_layout::sideCentre,
               quick_battle_layout::sideBottom - art::fontHeight(font),
               quick_battle_ui::light);
    }

    text::write(text, "Cost: %d/%d", companyCommander->rank * quick_battle_layout::rankCost, companyCommander->cost);
    centre(game,
           font,
           text.data(),
           quick_battle_layout::panelCentre,
           quick_battle_layout::footerY - art::fontHeight(font),
           quick_battle_ui::light);
}

} // namespace

void companyTitle(const Game * game, int companySlot, char * text, size_t size)
{
    const Session * session = &game->session;
    const char * name = session->strategicMap ? session->view.casualtyScreen.labels.at(companySlot).at(1).data() : "";
    text::write({text, size}, "Company %d%s%s", companySlot + 1, ((*name) != 0) ? "    " : "", name);
}

namespace
{

bool drawCompanyCard(Game * game,
                     QuickBattleSetup * quickBattleSetup,
                     bool ork,
                     std::array<char, game_limits::labelBytes> & label,
                     int i)
{
    const Company * company = &quickBattleSetup->companies.at(i);
    const int left = (ork ? 38 : 103) + ((i / 2) * (ork ? 331 : 223));
    const int top = (ork ? 166 : 151) + ((i % 2) * (ork ? 151 : 95));
    blit(&game->surface,
         (company->companyCommander != nullptr) ? &quickBattleSetup->box : &quickBattleSetup->blank.at(i),
         0,
         left,
         top,
         false);

    if (company->companyCommander == nullptr)
    {
        return true;
    }

    centre(game,
           game->setup.small_font.asFile(),
           company->companyCommander->name.data(),
           left + quick_battle_layout::nameX,
           top + quick_battle_layout::rankTop,
           palette::white);
    companyTitle(game, i, label.data(), sizeof label);
    const bool named = game->session.strategicMap && (game->session.view.casualtyScreen.labels.at(i).at(1).front() != 0);
    centre(game,
           game->setup.small_font.asFile(),
           label.data(),
           left + quick_battle_layout::nameX,
           top + (named ? quick_battle_layout::namedOffset : quick_battle_layout::unnamedOffset),
           palette::white);

    for (int j = 0; j < 4; j++)
    {
        const DetachmentCard * card = company->cards.at(j);

        if (card == nullptr)
        {
            continue;
        }

        if (j == 0)
        {
            icon(game,
                 game->card_icons.asImage(),
                 card->icons.at(1) / quick_battle_layout::iconBytes,
                 left + quick_battle_layout::secondIcon,
                 top + quick_battle_layout::iconTop);
        }

        icon(game,
             game->card_icons.asImage(),
             card->icons.front() / quick_battle_layout::iconBytes,
             left + quick_battle_layout::firstIcon,
             top + quick_battle_layout::iconTop);
        const UnitType * unitType = card->unitTypes.front();
        icon(game,
             game->unit_icons.asImage(),
             (unitType != nullptr) ? art::iconIndex(unitType->icon) : 0,
             left + quick_battle_layout::nameX + (j * quick_battle_layout::squadMemberPitch),
             top + quick_battle_layout::iconTop);
    }

    return false;
}

void regimentCards(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    const bool ork = game->session.armyType == army_type::ork;
    const int x = ork ? 215 : 219;
    const int y = ork ? 18 : 29;
    blit(&game->surface, &quickBattleSetup->header, 0, x, y, false);
    centre(game,
           game->font.asFile(),
           game->session.regiment.data(),
           x + quick_battle_layout::nameX,
           y + quick_battle_layout::titleOffset,
           quick_battle_ui::light);
    std::array<char, game_limits::labelBytes> label{};
    text::write(label, "Regiment %d", game->session.strategicMap ? game->session.campaignRegimentIndex + 1 : 1);
    centre(game,
           game->font.asFile(),
           label.data(),
           x + quick_battle_layout::nameX,
           y + quick_battle_layout::regimentY,
           palette::white);
    text::write(label, "%d available", game->setup.resourcePoints.at(quickBattleSetup->player));
    centre(game,
           game->font.asFile(),
           label.data(),
           x + quick_battle_layout::nameX,
           y + quick_battle_layout::detailTop,
           palette::white);

    for (int i = 0; i < 4; i++)
    {
        if (drawCompanyCard(game, quickBattleSetup, ork, label, i))
        {
            continue;
        }
    }
}

} // namespace

void drawQuickBattleSetup(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Surface * surface = &game->surface;

    if (game->screen == Screen::OptionalWeapons)
    {
        if (quickBattleSetup->optionalWeapons.from_roster)
        {
            drawCompanyScreen(game);
        }
        else
        {
            blit(surface, &quickBattleSetup->background, 0, 0, 0, false);
            regimentCards(game);
            controls(game, quickBattleSetup->army, false);
        }

        drawOptionalWeapons(game);
        return;
    }

    if (quickBattleSetup->companyScreen.active)
    {
        drawCompanyScreen(game);

        if (quickBattleSetup->companyScreen.transferScreen.count != 0)
        {
            drawTransferScreen(game);
        }

        if ((game->screen != Screen::CompanyScreen) &&
            ((quickBattleSetup->companyScreen.transferScreen.count == 0) || (game->screen == Screen::EmptyArmy)))
        {
            drawPrompt(game, quickBattleSetup->prompt.data());
        }

        return;
    }

    if (game->screen == Screen::MapPicker)
    {
        fill(surface, Rect{.x = 0, .y = 0, .w = canvas::width, .h = canvas::height}, 0);
        framePanel(game, quickBattleSetup->picker, &game->panel);
        const OptionControl * title = quickBattleSetup->maps.data();
        centre(game,
               game->font.asFile(),
               title->label.front().data(),
               title->rect.x + (title->rect.w / 2),
               title->rect.y + 1,
               title->ink);
        drawList(game, quickBattleSetup->maps.at(1).rect, true);
        bevel(surface,
              Rect{
                  .x = quick_battle_layout::previewLeft,
                  .y = quick_battle_layout::previewTop,
                  .w = quick_battle_layout::previewSide,
                  .h = quick_battle_layout::previewSide,
              },
              1,
              true);
        blit(surface, &quickBattleSetup->preview, 0, quick_battle_layout::previewLeft, quick_battle_layout::previewTop, false);
        controls(game, quickBattleSetup->maps, true);
        return;
    }

    blit(surface, &quickBattleSetup->background, 0, 0, 0, false);
    regimentCards(game);
    controls(game, quickBattleSetup->army, game->screen == Screen::Army);

    if (quickBattleSetup->companyScreen.transferScreen.count != 0)
    {
        drawTransferScreen(game);
    }

    if ((*quickBattleSetup->hint.data()) != 0)
    {
        const bool ork = game->session.armyType == army_type::ork;
        const Rect rect = ork ? Rect{.x = 73, .y = 449, .w = 480, .h = 13} : Rect{.x = 67, .y = 456, .w = 500, .h = 13};
        fill(surface, rect, quick_battle_ui::paper);
        paintText(surface, game->font.asFile(), quickBattleSetup->hint.data(), rect.x, rect.y, quick_battle_ui::light);
    }

    if ((game->screen == Screen::CompanyCommander) || (game->screen == Screen::Package))
    {
        framePanel(game, quickBattleSetup->chooser, game->session.armyType == army_type::ork ? &game->ork_panel : &game->panel);
        drawList(game, quickBattleSetup->companyCommanderControls.front().rect, false);
        companyCommanderPreview(game);
        controls(game, quickBattleSetup->companyCommanderControls, game->screen == Screen::CompanyCommander);
    }

    if ((game->screen == Screen::Package) || (game->screen == Screen::EmptyArmy) || (game->screen == Screen::Unspent) ||
        ((game->screen == Screen::RemoveCard) && !game->session.strategicMap))
    {
        drawPrompt(game, quickBattleSetup->prompt.data());
    }
}

namespace
{

void selectRow(const Game * game, int index)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    const bool maps = game->screen == Screen::MapPicker;
    const int visible = maps ? 9 : 7;

    if ((index < 0) || (index >= (maps ? quickBattleSetup->count : quickBattleSetup->total)) ||
        (index == quickBattleSetup->index))
    {
        return;
    }

    if (maps && !mapPreview(game, quickBattleSetup, index))
    {
        return;
    }

    quickBattleSetup->index = index;

    quickBattleSetup->first = std::min(index, quickBattleSetup->first);

    if (index >= quickBattleSetup->first + visible)
    {
        quickBattleSetup->first = index - visible + 1;
    }
}

} // namespace

/* Prefer the highlighted detachment, then scan from the first detachment slot. A class mismatch
   preserves the previous error. */
int buyCard(Game * game, const DetachmentCard * card)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Company * company = &quickBattleSetup->companies.at(quickBattleSetup->companySlot);

    if (card->cost > game->setup.resourcePoints.at(quickBattleSetup->player))
    {
        return quick_battle_layout::empty;
    }

    if (game->session.strategicMap &&
        ((company->assigned >= quick_battle_layout::serialLimit) ||
         (game->session.armies.front().cards.at(quick_battle_layout::lastDetachmentSlot) != nullptr)))
    {
        return quick_battle_layout::noSpace;
    }

    int error = quick_battle_layout::noSpace;

    for (int i = -1; i < 4; i++)
    {
        const int j = i < 0 ? company->current : i;

        if (company->cards.at(j) != nullptr)
        {
            error = quick_battle_layout::incompatibleNationality;
        }
        else if ((company->companyCommander->nationality.at(j) & card->nationality) == 0U)
        {
            error = quick_battle_layout::wrongClass;
        }
        else if ((company->companyCommander->category.at(j) & card->class_mask) != 0U)
        {
            company->cards.at(j) = card;
            company->serial.at(j) = ++company->assigned;
            company->current = j;
            const auto name = chooseName(
                &game->random, quickBattleSetup->detachmentCommanderPool, game->session.usedNames, card->nationality);
            text::write(company->detachmentCommanders.at(j), "%s", name.data());
            game->setup.resourcePoints.at(quickBattleSetup->player) -= card->cost;

            if (game->session.strategicMap)
            {
                insertCard(game, company, j);
            }

            return 0;
        }
    }

    return error;
}

namespace
{

void addCompany(Army & army, int companySlot, const CompanyCommander & companyCommander)
{
    army.roster.mask |= binary::bit(companySlot);
    army.companies++;
    auto & data = army.roster.companyCommander.at(companySlot);
    memcpy(data.data(), companyCommander.name.data(), record_size::titleBytes);
    data.at(record_size::titleBytes) = companyCommander.rank;

    for (int k = 0; k < quick_battle_layout::categoryCount; k++)
    {
        const unsigned mask = k < 4 ? companyCommander.nationality.at(k) : companyCommander.category.at(k - 4);

        for (int n = 0; n < 4; n++)
        {
            data.at(regiment_record::cursor + (sizeof(mask) * k) + n) = mask >> (binary::byteBits * static_cast<unsigned>(n));
        }
    }
}

void purchase(Game * game, bool defaults)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    const CompanyCommander * companyCommander = &quickBattleSetup->companyCommanders.at(quickBattleSetup->index);
    Company * company = &quickBattleSetup->companies.at(quickBattleSetup->companySlot);
    company->companyCommander = companyCommander;
    game->session.resourcePoints -= companyCommander->rank * quick_battle_layout::rankCost;
    game->setup.resourcePoints.at(quickBattleSetup->player) = game->session.resourcePoints;

    Session & session = game->session;
    if (session.strategicMap)
    {
        const int companySlot = quickBattleSetup->companySlot;
        Army & army = session.armies.front();
        addCompany(army, companySlot, *companyCommander);
        army.roster.currentCompany = companySlot;
        army.roster.nextSerial.at(companySlot) = 1;
        auto & labels = session.view.casualtyScreen.labels.at(companySlot);
        labels = {};
        text::write(labels.front(), "%d", companySlot + 1);
        session.campaignRegiments.at(session.campaignRegimentIndex).labels.at(companySlot) = labels;
    }

    if (!defaults)
    {
        openCompanyScreen(game);
        return;
    }

    for (int i = 0; i < 4; i++)
    {
        buyCard(game, companyCommander->package.at(i));
    }

    game->session.resourcePoints = game->setup.resourcePoints.at(quickBattleSetup->player);
    game->screen = Screen::Army;
    quickBattleSetup->focus = 0;
    message(resource(quickBattleSetup->resources.asFile(), "RegStr"),
            quick_battle_layout::regimentMessage,
            quickBattleSetup->hint.data(),
            sizeof quickBattleSetup->hint);
}

} // namespace

namespace
{

void assembleCompanies(Game * game,
                       QuickBattleSetup * quickBattleSetup,
                       Session * session,
                       int armyIndex,
                       RegimentRoster * army,
                       int & detachmentCount)
{
    for (int i = 0; i < 4; i++)
    {
        const Company * company = &quickBattleSetup->companies.at(i);

        if (company->companyCommander == nullptr)
        {
            continue;
        }

        addCompany(session->armies.at(armyIndex), i, *company->companyCommander);
        army->currentDetachmentSlot.at(i) = company->current;

        for (int j = 0; j < 4; j++)
        {
            const DetachmentCard * card = company->cards.at(j);

            if ((card == nullptr) || (card->count == 0))
            {
                continue;
            }

            Army & target = session->armies.at(armyIndex);
            target.cards.at(detachmentCount) = card;
            target.detachmentSlots.at(detachmentCount) = j + 1;
            target.company.at(detachmentCount) = i;
            army->serial.at(detachmentCount) = company->serial.at(j);

            memcpy(army->detachmentCommanders.at(detachmentCount).data(),
                   company->detachmentCommanders.at(j).data(),
                   sizeof army->detachmentCommanders.at(detachmentCount));
            addDetachment(*game, armyIndex, *card, detachmentCount++, nullptr);
        }
    }
}

void deployCompanies(Game * game,
                     QuickBattleSetup * quickBattleSetup,
                     Setup * d,
                     Session * session,
                     int armyIndex,
                     int first,
                     int detachmentCount)
{
    int item = 0;
    bool armed = true;

    for (int i = first; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if ((unit->unitType->flags & unit_type_flag::hasOptionalWeapons) == 0U)
        {
            continue;
        }

        /* The editor collected in this same order, for this player.
           Consume each matching chassis once, even in a mixed company. */
        if ((item >= quickBattleSetup->optionalWeapons.count) ||
            (quickBattleSetup->optionalWeapons.items.at(item).unitType != unit->unitType))
        {
            armed = false;
            break;
        }

        const UnitOptionalWeapons * unitWeapons = &quickBattleSetup->optionalWeapons.items.at(item++);
        int button = 0;

        for (int j = 0; std::cmp_less(j, unit->unitType->count); j++)
        {
            if (unit->unitType->weapons.at(j) != -1)
            {
                continue;
            }

            const Weapon * gun = unitWeapons->weapons.at(button++);

            if ((gun == nullptr) || !setSlotWeapon(&game->catalogue, *unit, j, gun->key))
            {
                armed = false;
            }
        }
    }

    session->flags |= quick_battle_layout::edited;
    session->zoom = board::fullZoom;
    session->turn = 0;
    session->selected = first;

    while ((session->selected < session->count) && ((session->units.at(session->selected).flags & unit_flag::destroyed) != 0U))
    {
        session->selected++;
    }

    if (session->selected == session->count)
    {
        session->selected = first;
    }

    session->view.first_row = session->deploymentFacing = session->departures_count = session->view.facing_dial_front = 0;
    session->moveInFormation = session->painted = session->show_hint = false;
    game->notice.front() = 0;
    std::array<char, quick_battle_ui::lineBytes> text{};
    const bool ok = armed && (item == quickBattleSetup->optionalWeapons.count) && (detachmentCount != 0) &&
                    deployArmy(*session, armyIndex, &game->random, game->playMode != 0) &&
                    message(resource(quickBattleSetup->resources.asFile(), "AnnBriefStr"), 1, text.data(), sizeof text) &&
                    (strncmp(text.data(), "%s", 2) == 0) && loadDeployment(game, quickBattleSetup->resources.asFile()) &&
                    ((armyIndex != firstHuman(*session)) ||
                     imageLoad(game->root, "tga/batt_1.tga", &session->view.briefingBackground, true)) &&
                    imageLoad(game->root,
                              session->armyType == army_type::ork ? "tga/o_setup.tga" : "tga/setup.tga",
                              &session->view.setup,
                              true) &&
                    loadSprites(game);
    game->quickBattleSetup.reset();
    freeSetup(d);
    game->pressed = game->focus = 0;

    if (!ok)
    {
        endSession(game);
        strcpy(game->notice.data(), "Cannot prepare the selected army for deployment.");
        return;
    }

    const auto armyLeader = session->armies.at(armyIndex).armyLeader;

    if (snprintf(session->view.caption.data(), session->view.caption.size(), "%s%s", armyLeader.data(), &text.at(2)) < 0)
    {
        session->view.caption.front() = '\0';
    }

    for (int i = first; i < session->count; i++)
    {
        session->units.at(i).id = UnitId{game->nextUnitId++};
    }

    game->screen = Screen::Briefing;
}

} // namespace

namespace
{

// Empty player slots are closed up, so the fourth player slot can become the third army.
void assignArmies(Session & session, const Setup & setup)
{
    constexpr int empty = 2;
    session.armyCount = 0;

    for (Army & army : session.armies)
    {
        army.human = false;
    }

    for (size_t playerSlot = 0; playerSlot < setup.armyType.size(); playerSlot++)
    {
        if (setup.armyType.at(playerSlot) == empty)
        {
            continue;
        }

        Army & army = session.armies.at(session.armyCount++);
        army.armyType = army_type::imperial + setup.armyType.at(playerSlot);
        army.human = setup.computer.at(playerSlot) == 0;
        army.resourcePoints = setup.resourcePoints.at(playerSlot);
        memcpy(army.armyLeader.data(), setup.armyLeaders.at(playerSlot).data(), sizeof army.armyLeader);
    }
}

bool beginArmies(Game & game)
{
    auto & session = game.session;
    const auto & map = game.quickBattleSetup->rows.at(game.quickBattleSetup->index).name;

    if (!loadMap(game.root, map.data(), session.map))
    {
        return false;
    }

    strcpy(session.quick_battle_map.data(), map.data());
    session.enemyRegion = (drawAt(&game.random, "quick_menu:1") % quick_battle_layout::mapCount) + 1;
    session.scenario = game.setup.scenario;
    assignArmies(session, game.setup);
    return prepareArmies(game, 0);
}

} // namespace

/* The map, region table and army type wallpaper become session resources.
   Copy roster values before destroying the editor and its company commander pool. */
void finishArmy(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Setup * d = &game->setup;
    Session * session = &game->session;

    if (session->strategicMap)
    {
        session->resourcePoints = game->editorResourcePoints = d->resourcePoints.front();
        commitRegiment(*session);
        closeQuickBattle(game);
        freeSetup(d);
        game->focus = game->pressed = 0;
        game->screen = Screen::StrategicMap;
        resumeStrategicMap(game);
        return;
    }

    if (quickBattleSetup->companyScreen.active)
    {
        d->update.cancel();
        session->resourcePoints = d->resourcePoints.at(quickBattleSetup->player);
        quickBattleSetup->optionalWeapons.from_roster = true;
        quickBattleSetup->companyScreen.active = false;
    }

    const int armyIndex = quickBattleSetup->player;

    if ((game->screen != Screen::OptionalWeapons) && openOptionalWeapons(game))
    {
        return;
    }

    RegimentRoster * army = &session->armies.at(armyIndex).roster;
    army->currentCompany = chosenCompany(*quickBattleSetup);
    army->resourcePoints = session->resourcePoints;

    const int first = session->count;
    int detachmentCount = 0;

    assembleCompanies(game, quickBattleSetup, session, armyIndex, army, detachmentCount);

    deployCompanies(game, quickBattleSetup, d, session, armyIndex, first, detachmentCount);
}

namespace
{

int armyWarning(const Game & game)
{
    const auto & setup = *game.quickBattleSetup;
    const bool companyScreen = setup.companyScreen.active;
    const int resourcePoints = companyScreen ? game.setup.resourcePoints.at(setup.player) : game.session.resourcePoints;
    const bool ask = (game.screen != Screen::Unspent) && (resourcePoints > quick_battle_layout::resourcePointsThreshold);

    // The Company Screen asks about unspent resource points before checking the units.
    if (companyScreen && ask && !game.session.strategicMap)
    {
        return quick_battle_layout::unspentResourcePoints;
    }

    std::array<const DetachmentCard *, board::detachmentSlots> cards{};
    size_t count = 0;

    for (const Company & company : setup.companies)
    {
        for (const auto * card : company.cards)
        {
            if (card != nullptr)
            {
                cards.at(count++) = card;
            }
        }
    }

    if (count == 0)
    {
        return companyScreen ? quick_battle_layout::emptyRegiment : quick_battle_layout::emptyArmy;
    }

    if (!game.session.strategicMap)
    {
        switch (checkArmy(game.session, setup.player, std::span{cards}.first(count)))
        {
            case ArmyComposition::StrikeCraftOnly:
                return quick_battle_layout::strikeCraftOnly;

            case ArmyComposition::TooLargeForRelief:
                return quick_battle_layout::tooLargeForRelief;

            case ArmyComposition::Ready:
                break;
        }
    }

    return ask ? quick_battle_layout::unspentResourcePoints : 0;
}

} // namespace

void acceptArmy(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    const int key = armyWarning(*game);

    if (key == 0)
    {
        finishArmy(game);
        return;
    }

    const Reader messages =
        resource(quickBattleSetup->resources.asFile(), key == quick_battle_layout::emptyArmy ? "RegStr" : "DetchStr");
    const bool warning = key != quick_battle_layout::unspentResourcePoints;

    if (!message(messages, key, quickBattleSetup->prompt.data(), sizeof quickBattleSetup->prompt) ||
        !layoutPrompt(game, quickBattleSetup->prompt.data()))
    {
        return;
    }

    if (warning)
    {
        game->answers.front().rect.x = (canvas::width - game->answers.front().rect.w) / 2;
    }
    else
    {
        for (int i = 0; i < 2; i++)
        {
            game->quick_battle_arrows.at(i).mirror(
                game->answers.at(i), game->answers.at(1 - i).rect, quickBattleSetup->maps.at(3 - i).art.asImage());
        }
    }

    game->screen = warning ? Screen::EmptyArmy : Screen::Unspent;
    game->focus = 0;
}

namespace
{

void changeRegiment(Session & session, QuickBattleSetup & quickBattleSetup, int direction)
{
    const int index = session.campaignRegimentIndex + direction;

    if (session.strategicMap && (index >= 0) && (index < session.campaignRegimentCount))
    {
        commitRegiment(session);
        selectCampaignRegiment(&session, index);
        importRegiment(quickBattleSetup, session);
    }
}

int firstVacancy(const QuickBattleSetup & quickBattleSetup)
{
    int companySlot = 0;

    while ((companySlot < 4) && (quickBattleSetup.companies.at(companySlot).companyCommander != nullptr))
    {
        companySlot++;
    }

    return companySlot;
}

bool handleCompanyCommand(int id, Game * game, QuickBattleSetup * quickBattleSetup)
{
    if ((id == quick_battle_layout::previous) || (id == quick_battle_layout::next))
    {
        changeRegiment(game->session, *quickBattleSetup, id == quick_battle_layout::previous ? -1 : 1);
        return true;
    }

    if ((id == quick_battle_layout::transferScreen) && game->session.strategicMap)
    {
        const int companySlot = firstVacancy(*quickBattleSetup);

        if (companySlot < 4)
        {
            transfer_list::openCompany(*game, companySlot);
        }

        return true;
    }

    if ((id == quick_battle_ui::add) || ((id >= quick_battle_ui::companySlot) && (id < quick_battle_ui::companySlot + 4)))
    {
        const int companySlot =
            id == quick_battle_ui::add ? firstVacancy(*quickBattleSetup) : id - quick_battle_ui::companySlot;

        if (companySlot == 4)
        {
            return true;
        }

        quickBattleSetup->companySlot = companySlot;

        if (quickBattleSetup->companies.at(companySlot).companyCommander != nullptr)
        {
            openCompanyScreen(game);
            return true;
        }

        quickBattleSetup->first = quickBattleSetup->index = 0;
        quickBattleSetup->focus = quick_battle_ui::companyCommanders;
        game->screen = Screen::CompanyCommander;
    }
    else if (id == quick_battle_ui::done)
    {
        acceptArmy(game);
    }

    return false;
}

bool handlePurchaseCommand(int id, Game * game, QuickBattleSetup * quickBattleSetup)
{
    if (id == quick_battle_ui::cancel)
    {
        game->screen = Screen::Army;
        quickBattleSetup->focus = quick_battle_ui::add;
    }
    else if (id == quick_battle_ui::done)
    {
        const CompanyCommander * companyCommander = &quickBattleSetup->companyCommanders.at(quickBattleSetup->index);
        const int left = game->session.resourcePoints - (companyCommander->rank * 50);

        if (left < 0)
        {
            return true;
        }

        if (left < companyCommander->cost)
        {
            purchase(game, false);
        }
        else
        {
            text::write(
                quickBattleSetup->prompt, "This CC's default units cost %d.\nPurchase them as well?", companyCommander->cost);

            if (!layoutPrompt(game, quickBattleSetup->prompt.data()))
            {
                return true;
            }

            game->screen = Screen::Package;
            game->focus = 0;
        }
    }

    return false;
}

void refundPurchase(Game * game, QuickBattleSetup & quickBattleSetup)
{
    const int transferSlot = quickBattleSetup.companyScreen.transferScreen.transferSlot;
    auto & resourcePoints = game->setup.resourcePoints.at(quickBattleSetup.player);

    if (!quickBattleSetup.companyScreen.active)
    {
        auto & company = quickBattleSetup.companies.at(transferSlot);
        game->session.resourcePoints += transfer_list::companyCost(company);
        resourcePoints = game->session.resourcePoints;
        company = {};
        return;
    }

    auto & company = quickBattleSetup.companies.at(quickBattleSetup.companySlot);
    auto & card = company.cards.at(transferSlot);
    resourcePoints += card->cost;
    card = nullptr;
    company.current = transferSlot;
    refreshCompanyScreen(game);
}

void command(Game * game, int id)
{
    if ((id != quick_battle_ui::mapList) && (id != quick_battle_ui::companyCommanders))
    {
        clickSound(game);
    }

    auto * quickBattleSetup = game->quickBattleSetup.get();

    if (game->screen == Screen::MapPicker)
    {
        if (id == quick_battle_ui::back)
        {
            closeSetup(game);
        }
        else if ((id == quick_battle_ui::continueButton) && !beginArmies(*game))
        {
            closeSetup(game);
            game->hover = -1;
            strcpy(game->notice.data(), "Cannot load map or regiment resources.");
        }
    }
    else if (game->screen == Screen::Army)
    {
        if (handleCompanyCommand(id, game, quickBattleSetup))
        {
            return;
        }
    }
    else if (game->screen == Screen::CompanyCommander)
    {
        if (handlePurchaseCommand(id, game, quickBattleSetup))
        {
            return;
        }
    }
    else if (game->screen == Screen::RepairQuote)
    {
        confirmRepair(game, id == affirmative);
    }
    else if ((game->screen == Screen::RemoveCard) && !game->session.strategicMap)
    {
        game->screen = quickBattleSetup->companyScreen.active ? Screen::CompanyScreen : Screen::Army;

        if (id == affirmative)
        {
            refundPurchase(game, *quickBattleSetup);
        }
    }
    else if (game->screen == Screen::Package)
    {
        purchase(game, id == affirmative);
    }
    else if ((game->screen == Screen::Unspent) && (id == affirmative))
    {
        acceptArmy(game);
    }
    else if (quickBattleSetup->companyScreen.active)
    {
        game->screen = Screen::CompanyScreen;
    }
    else
    {
        game->screen = Screen::Army;
        quickBattleSetup->focus = quick_battle_ui::done;
    }
}

bool isPrompt(Screen screen)
{
    return (screen != Screen::MapPicker) && (screen != Screen::CompanyCommander) && (screen != Screen::Army);
}

int defaultCommand(const Game * game)
{
    if (isPrompt(game->screen))
    {
        return affirmative + game->focus;
    }

    if (game->screen == Screen::MapPicker)
    {
        return quick_battle_ui::continueButton;
    }

    const int focus = game->quickBattleSetup->focus;
    return focus != 0 ? focus : quick_battle_ui::done;
}

void armyShortcut(Game * game, int key)
{
    if (key == 'a')
    {
        command(game, quick_battle_ui::add);
    }
    else if (key == 'd')
    {
        command(game, quick_battle_ui::done);
    }
    else if ((key == 'n') || (key == 'b'))
    {
        command(game, key == 'n' ? quick_battle_layout::next : quick_battle_layout::previous);
    }
    else if ((key >= '1') && (key <= '4'))
    {
        command(game, quick_battle_ui::companySlot + key - '1');
    }
}

void quickBattleKey(Game * game, int key)
{
    constexpr int escape = 27;
    const bool prompt = isPrompt(game->screen);
    const bool companyCommander = game->screen == Screen::CompanyCommander;

    if (key == escape)
    {
        if (game->screen == Screen::Package)
        {
            purchase(game, false);
        }
        else if (prompt || companyCommander)
        {
            command(game, prompt ? negative : quick_battle_ui::cancel);
        }
        else if (game->session.strategicMap)
        {
            acceptArmy(game);
        }
        else
        {
            closeSetup(game);
        }
    }
    else if (key == '\r')
    {
        if (companyCommander)
        {
            handlePurchaseCommand(quick_battle_ui::done, game, game->quickBattleSetup.get());
        }
        else
        {
            command(game, defaultCommand(game));
        }
    }
    else if (prompt)
    {
        if ((key == '\t') && (game->screen != Screen::EmptyArmy))
        {
            game->focus = static_cast<int>(static_cast<unsigned>(game->focus) ^ 1U);
        }
    }
    else if (game->screen == Screen::Army)
    {
        armyShortcut(game, key);
    }
    else if ((key == key_code::keyDown) || (key == key_code::keyUp))
    {
        selectRow(game, game->quickBattleSetup->index + (key == key_code::keyUp ? -1 : 1));
    }
    else if (companyCommander && key == 'c')
    {
        command(game, quick_battle_ui::cancel);
    }
}

void scrollList(Game * game, Rect rect, Input input)
{
    const QuickBattleSetup * quickBattleSetup = game->quickBattleSetup.get();
    const bool maps = game->screen == Screen::MapPicker;
    const int pitch = maps ? mapPitch : companyCommanderPitch;
    rect.h -= rect.h % pitch;

    if (input.x < rect.x + rect.w - scrollWidth)
    {
        selectRow(game, quickBattleSetup->first + ((input.y - rect.y) / pitch));
    }
    else
    {
        scroll_bar::press(*game,
                          scroll_bar::listBar(rect),
                          quickBattleSetup->index,
                          maps ? quickBattleSetup->count : quickBattleSetup->total,
                          rect.h / pitch,
                          [](Game & owner, int row) { selectRow(&owner, row); });
    }
}

void armyHint(QuickBattleSetup * quickBattleSetup, int key, bool campaign)
{
    constexpr int occupiedCompanySlot = 202;
    constexpr int vacantCompanySlot = 203;

    if ((key >= quick_battle_ui::companySlot) && (key < quick_battle_ui::companySlot + 4))
    {
        key = quickBattleSetup->companies.at(key - quick_battle_ui::companySlot).companyCommander != nullptr
                  ? occupiedCompanySlot
                  : vacantCompanySlot;

        if (campaign)
        {
            key -= 2;
        }
    }

    message(resource(quickBattleSetup->resources.asFile(), "RegStr"),
            key,
            quickBattleSetup->hint.data(),
            sizeof quickBattleSetup->hint);
}

std::span<const OptionControl> quickBattleControls(const Game * game)
{
    if (game->screen == Screen::MapPicker)
    {
        return game->quickBattleSetup->maps;
    }

    if (game->screen == Screen::CompanyCommander)
    {
        return game->quickBattleSetup->companyCommanderControls;
    }

    return game->quickBattleSetup->army;
}

int controlHit(Game * game, Input input)
{
    if (isPrompt(game->screen))
    {
        const Button * buttons = (game->screen == Screen::Unspent ? game->quick_battle_arrows : game->answers).data();
        const int count = (game->screen == Screen::EmptyArmy) || (game->screen == Screen::Disabled) ? 1 : 2;
        const int hit = buttonAt(buttons, count, input.x, input.y);

        if (hit != 0)
        {
            game->focus = hit - game->answers.front().command;
        }

        return hit;
    }

    constexpr int listControl = 6;
    int hit = 0;

    for (const auto & item : quickBattleControls(game))
    {
        const Rect rect = item.rect;

        if ((input.x < rect.x) || (input.y < rect.y) || (input.x >= rect.x + rect.w) || (input.y >= rect.y + rect.h))
        {
            continue;
        }

        hit = item.id;
        game->quickBattleSetup->focus = hit;

        if ((item.type == listControl) && (input.type == EventType::Down))
        {
            scrollList(game, rect, input);
        }

        if (game->screen == Screen::Army)
        {
            armyHint(game->quickBattleSetup.get(), hit, game->session.strategicMap != nullptr);
        }
    }

    return hit;
}

} // namespace

void quickBattleInput(Game * game, Input input)
{
    const auto * quickBattleSetup = game->quickBattleSetup.get();

    if (input.type == EventType::Quit)
    {
        if (game->session.strategicMap)
        {
            finishArmy(game);
            return;
        }

        closeSetup(game);
        return;
    }

    if (game->screen == Screen::OptionalWeapons)
    {
        optionalWeaponsInput(game, input);
        return;
    }

    if (game->screen == Screen::CompanyScreen)
    {
        companyScreenInput(game, input);
        return;
    }

    if (quickBattleSetup->companyScreen.transferScreen.count != 0)
    {
        transferScreenInput(game, input);

        if ((game->screen == Screen::Army) && (input.type == EventType::Up))
        {
            // Closing a modal can expose a newly vacated company slot under the cursor.
            controlHit(game, input);
        }

        return;
    }

    if (input.type == EventType::Key)
    {
        quickBattleKey(game, input.key);
        return;
    }

    game->x = input.x;
    game->y = input.y;
    const int hit = controlHit(game, input);

    if ((game->screen == Screen::Army) && (binary::masked(input.key, cursor_button::cursorRight) != 0))
    {
        if (input.type == EventType::Down)
        {
            game->pressed = -hit;
        }
        else if (input.type == EventType::Up)
        {
            const bool activate = game->pressed == -hit;
            game->pressed = 0;

            if (activate && (hit >= quick_battle_ui::companySlot) && (hit < quick_battle_ui::companySlot + 4))
            {
                transfer_list::openCompany(*game, hit - quick_battle_ui::companySlot);
            }
        }

        return;
    }

    if (input.type == EventType::Down)
    {
        game->pressed = hit;
    }

    if (input.type == EventType::Up)
    {
        if ((hit != 0) && (hit == game->pressed))
        {
            command(game, hit);
        }

        game->pressed = 0;
    }
}
