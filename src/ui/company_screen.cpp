#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/platform/files.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include "ui/quick_battle.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <span>
#include <string_view>
#include <utility>

namespace company_screen_layout
{

constexpr int orkCards = 11;
constexpr int imperialCards = 15;
constexpr int imperialException = 11140;
constexpr int orkException = 13136;
constexpr int armyTypeStride = 1000;
constexpr int orkFamily = 13;
constexpr int firstImperial = 11000;
constexpr uint32_t reservedCardFlags = 0x6000U;
constexpr int quickBattleMessage = 208;
constexpr int refreshMs = 10;
constexpr int labelCount = 26;
constexpr int firstLabel = 310;
constexpr int cardCentre = 90;
constexpr int secondLabel = 14;
constexpr int firstLabelY = 20;
constexpr int secondLabelY = 50;
constexpr int lastLabel = 336;
constexpr int cardWidth = 181;
constexpr int cardHeight = 200;
constexpr int cardRight = 180;
constexpr int cardBottom = 199;
constexpr int labelBytes = 48;
constexpr int titleColour = 0x3def;
constexpr int descriptionTop = 121;
constexpr int candidateNameY = 7;
constexpr int nameY = 14;
constexpr int candidateCategoryY = 19;
constexpr int categoryY = 26;
constexpr int iconBytes = 800;
constexpr int iconLeft = 5;
constexpr int iconPitch = 25;
constexpr int iconTop = 176;
constexpr int lastIcon = 155;
constexpr int shortCountX = 137;
constexpr int countX = 148;
constexpr int candidateCountY = 174;
constexpr int entryEdge = 159;
constexpr int entryHeight = 26;
constexpr int entryFill = 0x3000;
constexpr int entryWidth = 160;
constexpr int entryHighlight = 0x7800;
constexpr int entryIconTop = 27;
constexpr int entryShadow = 0x1800;
constexpr int entryCentre = 79;
constexpr int singleLine = 8;
constexpr int entrySecondLine = 13;
constexpr int secondIcon = 135;
constexpr int fieldBytes = 32;
constexpr int entryDetail = 35;
constexpr int shadeWidth = 162;
constexpr Rect bar = {.x = 596, .y = 13, .w = 16, .h = 149};
constexpr int scrollWidth = 18;
constexpr int buttonType = 7;
constexpr int cardLeft = 25;
constexpr int bannerY = 6;
constexpr int captionBytes = 96;
constexpr int orkRank = 2010;
constexpr int imperialRank = 2000;
constexpr int rankLimit = 8;
constexpr int titleX = 208;
constexpr int rankTop = 9;
constexpr int nameTop = 24;
constexpr int cardPitch = 186;
constexpr int cardTop = 47;
constexpr int rowPitch = 205;
constexpr int candidateX = 434;
constexpr int candidateY = 188;
constexpr int imageX = 449;
constexpr int imageY = 227;
constexpr int imageWidth = 156;
constexpr int imageHeight = 78;
constexpr int imageLeft = 40;
constexpr int imageTop = 86;
constexpr int leftAnchor = 80;
constexpr int rightAnchor = 77;
constexpr int candidateAnchor = 75;
constexpr int candidatePreviewSlot = 4;
constexpr int costY = 397;
constexpr int costCentre = 524;
constexpr int costBaseline = 405;
constexpr int hintLeft = 27;
constexpr int hintWidth = 363;
constexpr int confirmMessage = 906;
constexpr int insufficientMessage = 905;
constexpr int classStride = 100;
constexpr int decimalBase = 10;
constexpr int scrollX = 593;
constexpr int listY = 12;

} // namespace company_screen_layout

namespace company_screen_id
{

constexpr int previous = 100;
constexpr int next = previous + 1;
constexpr int detachment = 206;
constexpr int buy = 210;
constexpr int repair = 216;
constexpr int listControl = 1000;
constexpr int codexButton = 2200;
constexpr int returnArmy = 1015;
constexpr int white = 0x7fff;
constexpr int rowHeight = 50;
constexpr int visible = 3;

} // namespace company_screen_id

void freeCompanyScreen(CompanyScreen * companyScreen)
{
    *companyScreen = CompanyScreen{};
}

namespace
{

bool loadCompanyScreen(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    CompanyScreen * companyScreen = &quickBattleSetup->companyScreen;
    const char * root = game->root;
    const bool ork = game->session.armyType == army_type::ork;
    Rect area{};
    companyScreen->strings = resource(quickBattleSetup->resources.asFile(), "DetchStr");
    companyScreen->cards.allocate(game->catalogue.detachmentCardCount);
    companyScreen->previews.allocate(company_screen_layout::candidatePreviewSlot + 1);
    game->setup.plane.allocate(size_t{company_screen_layout::imageWidth} * company_screen_layout::imageHeight);
    companyScreen->controls_count = ork ? company_screen_layout::orkCards : company_screen_layout::imperialCards;
    return companyScreen->cards && companyScreen->previews && game->setup.plane && !companyScreen->strings.failed &&
           readAsset(root, "set.muk", &game->setup.sets) &&
           readControls(companyScreen->controls.data(),
                        &area,
                        root,
                        resource(quickBattleSetup->resources.asFile(), ork ? "OrkDtchScrn" : "ImpDtchScrn"),
                        companyScreen->controls_count) &&
           imageLoad(root, ork ? "tga/oc1.tga" : "tga/ic1.tga", &companyScreen->background, true) &&
           imageLoad(root, ork ? "bin/odtchbox.img" : "bin/idtchbox.img", &companyScreen->box, false) &&
           imageLoad(root, ork ? "bin/odchbxdk.img" : "bin/idchbxdk.img", &companyScreen->empty, false) &&
           imageLoad(root, ork ? "bin/odtchhdr.img" : "bin/idtchhdr.img", &companyScreen->banner, false) &&
           imageLoad(root, ork ? "bin/odtchrc.img" : "bin/idtchrc.img", &companyScreen->costImage, false);
}

bool costOrder(const DetachmentCard * card, const DetachmentCard * b)
{
    return card->cost == b->cost ? card->key < b->key : card->cost < b->cost;
}

bool isAvailable(const Session & session, const Company & company, const DetachmentCard * item)
{
    if (session.strategicMap)
    {
        const auto index = static_cast<unsigned>(item->key - company_screen_layout::firstImperial);
        return (index < company_screen_layout::armyTypeStride) && (session.unlocks.at(index) != 0U);
    }

    // Commissars and War Bosses leave the purchase list until their detachment slot is vacated.
    return ((item->flags & company_screen_layout::reservedCardFlags) == 0U) || !std::ranges::contains(company.cards, item);
}

void collectRosterCards(const Game * game, bool narrow, CompanyScreen * companyScreen, const Company * company)
{
    uint32_t nationalities = 0;
    uint32_t classes = 0;

    for (int i = 0; i < 4; i++)
    {
        if (company->cards.at(i) == nullptr)
        {
            nationalities |= company->companyCommander->nationality.at(i);
            classes |= company->companyCommander->category.at(i);
        }
    }

    const DetachmentCard * old =
        narrow && (companyScreen->count != 0) ? companyScreen->cards.at(companyScreen->index) : nullptr;
    const size_t count = narrow ? static_cast<size_t>(companyScreen->count) : game->catalogue.detachmentCardCount;
    companyScreen->count = companyScreen->index = companyScreen->first = 0;

    for (size_t i = 0; i < count; i++)
    {
        const DetachmentCard * item =
            narrow ? companyScreen->cards.at(i)
                   : &storage::at(std::span{game->catalogue.detachmentCards, game->catalogue.detachmentCardCount}, i);

        const bool special =
            (item->key == company_screen_layout::imperialException) || (item->key == company_screen_layout::orkException);
        if ((special && !game->specialUnits) || (item->count == 0))
        {
            continue;
        }

        if ((item->key / company_screen_layout::armyTypeStride == company_screen_layout::orkFamily) !=
            (game->session.armyType == army_type::ork))
        {
            continue;
        }

        if (!isAvailable(game->session, *company, item))
        {
            continue;
        }

        if (((item->class_mask & classes) == 0U) || (!narrow && ((item->nationality & nationalities) == 0U)))
        {
            continue;
        }

        if (item == old)
        {
            companyScreen->index = companyScreen->count;
        }

        companyScreen->cards.at(companyScreen->count++) = item;
    }

    if (!narrow)
    {
        std::ranges::sort(companyScreen->cards.view().first(companyScreen->count), costOrder);
    }
}

/* Combine the two masks separately. After a purchase, narrow existing rows by class
   without moving the cursor. */
void filterCompanyScreen(const Game * game, bool narrow)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    CompanyScreen * companyScreen = &quickBattleSetup->companyScreen;
    const Company * company = &quickBattleSetup->companies.at(quickBattleSetup->companySlot);
    collectRosterCards(game, narrow, companyScreen, company);

    // Rebinding the list starts the candidate in phase with a new purchase,
    // even when the same card remains selected.
    companyScreen->previews.at(company_screen_layout::candidatePreviewSlot).unitType = nullptr;

    if (companyScreen->index >= company_screen_id::visible)
    {
        companyScreen->first = companyScreen->index < companyScreen->count - company_screen_id::visible
                                   ? companyScreen->index
                                   : companyScreen->count - company_screen_id::visible;
    }

    companyScreen->repaint_list = narrow;
}

int neighbour(const QuickBattleSetup * quickBattleSetup, int id)
{
    const int step = id == company_screen_id::previous ? -1 : 1;

    for (int i = quickBattleSetup->companySlot + step; (i >= 0) && (i < 4); i += step)
    {
        if (quickBattleSetup->companies.at(i).companyCommander != nullptr)
        {
            return i;
        }
    }

    return -1;
}

int shortage(const Game * game, int detachmentSlot);

int hitControl(const Game * game, int x, int y)
{
    const CompanyScreen * companyScreen = &game->quickBattleSetup->companyScreen;

    for (int i = 0; i < companyScreen->controls_count; i++)
    {
        const OptionControl * c = &companyScreen->controls.at(i);
        const Rect rect = c->rect;

        if ((x < rect.x) || (x >= rect.x + rect.w) || (y < rect.y) || (y >= rect.y + rect.h))
        {
            continue;
        }

        // A repair marker overlays its detachment card. Once replenished,
        // the hidden control must let the same click reach the card below.
        if ((c->id >= company_screen_id::repair) && (c->id < company_screen_id::repair + 4) &&
            (shortage(game, c->id - company_screen_id::repair) < 0))
        {
            continue;
        }

        return c->id;
    }

    return 0;
}

void hint(const Game * game, int id)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();

    if ((id >= company_screen_id::detachment) && (id < company_screen_id::buy))
    {
        id = (game->session.strategicMap ? company_screen_id::detachment : company_screen_layout::quickBattleMessage) +
             ((quickBattleSetup->companies.at(quickBattleSetup->companySlot).cards.at(id - company_screen_id::detachment) ==
               nullptr)
                  ? 1
                  : 0);
    }
    else if ((id >= company_screen_id::repair) && (id < company_screen_id::repair + 4))
    {
        id = company_screen_id::repair;
    }

    quickBattleSetup->hint.front() = 0;

    if (id != 0)
    {
        message(quickBattleSetup->companyScreen.strings, id, quickBattleSetup->hint.data(), sizeof quickBattleSetup->hint);
    }
}

} // namespace

void refreshCompanyScreen(Game * game)
{
    CompanyScreen * companyScreen = &game->quickBattleSetup->companyScreen;
    filterCompanyScreen(game, false);
    companyScreen->repaint_list = true;
    hint(game, hitControl(game, game->x, game->y));
}

void openCompanyScreen(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    CompanyScreen * companyScreen = &quickBattleSetup->companyScreen;

    if (!companyScreen->cards && !loadCompanyScreen(game))
    {
        freeCompanyScreen(companyScreen);
        game->screen = Screen::Army;
        text::write(quickBattleSetup->hint, "%s", "Cannot load the detachment editor.");
        return;
    }

    selectRosterCompany(game, quickBattleSetup->companySlot);
    filterCompanyScreen(game, false);
    quickBattleSetup->focus = hitControl(game, game->x, game->y);
    hint(game, quickBattleSetup->focus);

    if (game->session.strategicMap && (quickBattleSetup->focus == 0))
    {
        quickBattleSetup->focus = company_screen_id::listControl;
    }

    companyScreen->list_selected = !game->session.strategicMap;
    companyScreen->active = true;
    game->screen = Screen::CompanyScreen;
    game->setup.started = game->now;
    game->timers.schedule(game->setup.update, companyScreen, company_screen_layout::refreshMs, game->now);
}

namespace
{

void restrictions(Game * game, const CompanyCommander * companyCommander, int detachmentSlot, int x, int y)
{
    static constexpr std::array<uint32_t, 26> masks = {
        {
            1, 2, 4, 7, 16, 32, 255, 8, 64, 256, 512, 1024, 2048, 3840, 1, 2, 16, 8, 4, 32, 128, 64, 12, 136, 140, 48,
        },
    };
    const Reader table = game->quickBattleSetup->companyScreen.strings;
    std::array<char, quick_battle_ui::lineBytes> label{};

    for (int i = 0; i < company_screen_layout::labelCount; i++)
    {
        const uint32_t mask =
            i < 14 ? companyCommander->nationality.at(detachmentSlot) : companyCommander->category.at(detachmentSlot);

        if ((mask == (masks.at(i) << binary::wordBits)) &&
            message(table, company_screen_layout::firstLabel + i, label.data(), sizeof label))
        {
            centre(game,
                   game->font.asFile(),
                   label.data(),
                   x + company_screen_layout::cardCentre,
                   y + (i < company_screen_layout::secondLabel ? company_screen_layout::firstLabelY
                                                               : company_screen_layout::secondLabelY),
                   quick_battle_ui::light);
        }
    }

    if ((companyCommander->category.at(detachmentSlot) == UINT32_MAX) &&
        message(table, company_screen_layout::lastLabel, label.data(), sizeof label))
    {
        centre(game,
               game->font.asFile(),
               label.data(),
               x + company_screen_layout::cardCentre,
               y + company_screen_layout::secondLabelY,
               quick_battle_ui::light);
    }
}

int shortage(const Game * game, int detachmentSlot)
{
    const Session * session = &game->session;

    if (session->strategicMap)
    {
        for (int i = 0; (i < board::detachmentSlots) && (session->armies.front().cards.at(i) != nullptr); i++)
        {
            if (std::cmp_equal(session->armies.front().company.at(i), game->quickBattleSetup->companySlot) &&
                (session->armies.front().detachmentSlots.at(i) == detachmentSlot + 1) &&
                (session->armies.front().roster.hasMissingUnits.at(i) != 0U))
            {
                return i;
            }
        }
    }

    return -1;
}

void drawCardPreview(Game * game, int previewSlot, const UnitType * unitType)
{
    const uint32_t tick = game->setup.update.start();

    if (tick == game->setup.started)
    {
        return;
    }

    auto & companyScreen = game->quickBattleSetup->companyScreen;
    const bool candidate = previewSlot == company_screen_layout::candidatePreviewSlot;
    auto & image = companyScreen.previews.at(previewSlot);

    if (image.unitType != unitType)
    {
        // Keep the first hot-seat player's deployment pages alive while browsing the second army.
        companyScreen.previewPages.swap(game->session.view.pages);
        art::loadPreview(game, image, unitType);
        companyScreen.previewPages.swap(game->session.view.pages);
        image.started = tick;
    }

    const Rect bounds{
        .x = candidate ? company_screen_layout::imageX
                       : company_screen_layout::imageLeft + (company_screen_layout::cardPitch * (previewSlot / 2)),
        .y = candidate ? company_screen_layout::imageY
                       : company_screen_layout::imageTop + (company_screen_layout::rowPitch * (previewSlot % 2)),
        .w = company_screen_layout::imageWidth,
        .h = company_screen_layout::imageHeight,
    };
    const int anchor = previewSlot < 2 ? company_screen_layout::leftAnchor : company_screen_layout::rightAnchor;
    art::drawPreview(game, image, bounds, candidate ? company_screen_layout::candidateAnchor : anchor, candidate ? 1 : 0, tick);
}

void panel(Game * game, const Company * company, int j, int x, int y)
{
    CompanyScreen * companyScreen = &game->quickBattleSetup->companyScreen;
    const bool candidate = j < 0;
    const DetachmentCard * card = nullptr;

    if (candidate)
    {
        card = companyScreen->count != 0 ? companyScreen->cards.at(companyScreen->index) : nullptr;
    }
    else
    {
        card = company->cards.at(j);
    }

    Surface * surface = &game->surface;
    blit(surface, (card != nullptr) ? &companyScreen->box : &companyScreen->empty, 0, x, y, false);
    const int previewSlot = candidate ? company_screen_layout::candidatePreviewSlot : j;

    if (card == nullptr)
    {
        companyScreen->previews.at(previewSlot).unitType = nullptr;

        if (candidate)
        {
            return;
        }

        if (std::cmp_equal(j, company->current))
        {
            fill(surface, Rect{.x = x, .y = y, .w = company_screen_layout::cardWidth, .h = 1}, quick_battle_ui::highlight);
            fill(surface, Rect{.x = x, .y = y, .w = 1, .h = company_screen_layout::cardHeight}, quick_battle_ui::highlight);
            fill(surface,
                 Rect{.x = x + company_screen_layout::cardRight, .y = y, .w = 1, .h = company_screen_layout::cardHeight},
                 quick_battle_ui::highlight);
            fill(surface,
                 Rect{.x = x, .y = y + company_screen_layout::cardBottom, .w = company_screen_layout::cardWidth, .h = 1},
                 quick_battle_ui::highlight);
        }

        restrictions(game, company->companyCommander, j, x, y);
        return;
    }

    drawCardPreview(game, previewSlot, card->unitTypes.front());
    const File font = game->setup.small_font.asFile();
    std::array<char, company_screen_layout::labelBytes> text{};

    if (!candidate)
    {
        text::write(text, "Detachment %d", static_cast<int8_t>(company->serial.at(j)));
        centre(game, font, text.data(), x + company_screen_layout::cardCentre, y + 3, company_screen_layout::titleColour);
        centre(game,
               font,
               company->detachmentCommanders.at(j).data(),
               x + company_screen_layout::cardCentre,
               y + company_screen_layout::descriptionTop,
               company_screen_id::white);
    }

    centre(game,
           font,
           card->name.data(),
           x + company_screen_layout::cardCentre,
           y + (candidate ? company_screen_layout::candidateNameY : company_screen_layout::nameY),
           company_screen_id::white);
    centre(game,
           font,
           card->category.data(),
           x + company_screen_layout::cardCentre,
           y + (candidate ? company_screen_layout::candidateCategoryY : company_screen_layout::categoryY),
           company_screen_id::white);

    for (int k = 0; k < 2; k++)
    {
        icon(game,
             game->card_icons.asImage(),
             card->icons.at(k) / company_screen_layout::iconBytes,
             x + company_screen_layout::iconLeft + (company_screen_layout::iconPitch * k),
             y + company_screen_layout::iconTop);
    }

    icon(game,
         game->unit_icons.asImage(),
         card->unitTypes.front()->icon / company_screen_layout::iconBytes,
         x + company_screen_layout::lastIcon,
         y + company_screen_layout::iconTop);
    const int detachment = candidate ? -1 : shortage(game, j);

    if (detachment >= 0)
    {
        text::write(text, "%u of %d", game->session.armies.front().roster.strength.at(detachment), card->count);
        centre(game,
               font,
               text.data(),
               x + company_screen_layout::shortCountX,
               y + company_screen_layout::iconTop,
               company_screen_id::white);
    }
    else
    {
        text::write(text, "%d", card->count);
        centre(game,
               font,
               text.data(),
               x + company_screen_layout::countX,
               y + (candidate ? company_screen_layout::candidateCountY : company_screen_layout::iconTop),
               company_screen_id::white);
    }
}

void cardRow(Game * game, const DetachmentCard * card, int x, int y, bool selected)
{
    Surface * surface = &game->surface;
    const File font = game->setup.small_font.asFile();
    const int ink = selected ? static_cast<int>(quick_battle_ui::light) : company_screen_id::white;
    fill(surface,
         Rect{.x = x, .y = y, .w = company_screen_layout::entryEdge, .h = company_screen_layout::entryHeight},
         company_screen_layout::entryFill);
    fill(surface, Rect{.x = x, .y = y, .w = company_screen_layout::entryWidth, .h = 1}, company_screen_layout::entryHighlight);
    fill(
        surface, Rect{.x = x, .y = y, .w = 1, .h = company_screen_layout::entryIconTop}, company_screen_layout::entryHighlight);
    fill(surface,
         Rect{.x = x + company_screen_layout::entryEdge, .y = y, .w = 1, .h = company_screen_layout::entryIconTop},
         company_screen_layout::entryShadow);
    fill(surface,
         Rect{.x = x, .y = y + company_screen_layout::entryHeight, .w = company_screen_layout::entryWidth, .h = 1},
         company_screen_layout::entryShadow);
    centre(game,
           font,
           card->name.data(),
           x + company_screen_layout::entryCentre,
           y + (((*card->category.data()) != 0) ? 3 : company_screen_layout::singleLine),
           ink);
    centre(game,
           font,
           card->category.data(),
           x + company_screen_layout::entryCentre,
           y + company_screen_layout::entrySecondLine,
           ink);
    icon(game,
         game->card_icons.asImage(),
         card->icons.front() / company_screen_layout::iconBytes,
         x + 4,
         y + company_screen_layout::entryIconTop);
    icon(game,
         game->card_icons.asImage(),
         card->icons.at(1) / company_screen_layout::iconBytes,
         x + company_screen_layout::secondIcon,
         y + company_screen_layout::entryIconTop);
    std::array<char, company_screen_layout::fieldBytes> text{};
    text::write(text, "Cost:  %d", card->cost);
    centre(game,
           font,
           text.data(),
           x + company_screen_layout::entryCentre,
           y + company_screen_layout::entryDetail,
           company_screen_id::white);

    if (card->cost > game->setup.resourcePoints.at(game->quickBattleSetup->player))
    {
        for (int j = y; j < y + company_screen_id::rowHeight; j++)
        {
            for (int i = x; i < x + company_screen_layout::shadeWidth; i++)
            {
                surface->pixels.at(j).at(i) = binary::masked((surface->pixels.at(j).at(i) >> 1U), palette::halfMask);
            }
        }
    }
}

void drawCompanyScreenControls(Game * game,
                               const QuickBattleSetup * quickBattleSetup,
                               CompanyScreen * companyScreen,
                               Surface * surface,
                               bool focus)
{
    const Rect list = {.x = 433, .y = 12, .w = 180, .h = 150};
    const bool rowsOnly =
        companyScreen->repaint_list && ((game->screen == Screen::CompanyScreen) || game->session.strategicMap);

    if (rowsOnly)
    {
        bevel(surface, list, 1, focus);
    }

    fill(surface, list, companyScreen->controls.front().paper);

    for (int i = companyScreen->first; (game->screen != Screen::OptionalWeapons) && (i < companyScreen->count) &&
                                       (i < companyScreen->first + company_screen_id::visible);
         i++)
    {
        const int y = list.y + ((i - companyScreen->first) * company_screen_id::rowHeight);
        fill(surface,
             Rect{.x = list.x, .y = y, .w = list.w - company_screen_layout::scrollWidth, .h = company_screen_id::rowHeight},
             quick_battle_ui::paper);
        cardRow(game,
                companyScreen->cards.at(i),
                list.x,
                y,
                (i == companyScreen->index) && (quickBattleSetup->focus == company_screen_id::listControl) &&
                    companyScreen->list_selected);
    }

    bevel(surface, company_screen_layout::bar, 1, focus);
    scroll_bar::draw(*game,
                     game->setup.scroll,
                     company_screen_layout::bar,
                     game->screen == Screen::OptionalWeapons ? 0 : companyScreen->index,
                     companyScreen->count,
                     focus);

    if (!rowsOnly)
    {
        bevel(surface, list, 1, focus);
    }

    for (int i = 0; i < companyScreen->controls_count; i++)
    {
        const OptionControl * button = &companyScreen->controls.at(i);
        const int id = button->id;

        if (button->type != company_screen_layout::buttonType)
        {
            continue;
        }

        if ((id >= company_screen_id::repair) && (id < company_screen_id::repair + 4))
        {
            if (shortage(game, id - company_screen_id::repair) >= 0)
            {
                blit(surface, &button->art, 0, button->rect.x, button->rect.y, false);
            }

            continue;
        }

        const int state = game->pressed == id ? 2 : static_cast<int>(quickBattleSetup->focus == id);
        int frame = game->screen != Screen::CompanyScreen ? 0 : state;

        if (((id == company_screen_id::previous) || (id == company_screen_id::next)) && (neighbour(quickBattleSetup, id) < 0))
        {
            frame = 3;
        }

        blit(surface, &button->art, frame, button->rect.x, button->rect.y, true);
    }
}

} // namespace

void drawCompanyScreen(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    CompanyScreen * companyScreen = &quickBattleSetup->companyScreen;
    const Company * company = &quickBattleSetup->companies.at(quickBattleSetup->companySlot);
    Surface * surface = &game->surface;
    const bool ork = game->session.armyType == army_type::ork;
    blit(surface, &companyScreen->background, 0, 0, 0, false);
    blit(surface, &companyScreen->banner, 0, company_screen_layout::cardLeft, company_screen_layout::bannerY, true);
    std::array<char, company_screen_layout::captionBytes> text{};
    std::array<char, company_screen_layout::fieldBytes> rank{};
    const int level = company->companyCommander->rank;

    if (message(quickBattleSetup->strings,
                (ork ? company_screen_layout::orkRank : company_screen_layout::imperialRank) +
                    (level >= company_screen_layout::rankLimit ? 4 : level / 2),
                rank.data(),
                sizeof rank))
    {
        text::write(text, "%s %s", rank.data(), company->companyCommander->name.data());
        centre(game,
               game->font.asFile(),
               text.data(),
               company_screen_layout::titleX,
               company_screen_layout::rankTop,
               company_screen_id::white);
    }

    companyTitle(game, quickBattleSetup->companySlot, text.data(), sizeof text);
    centre(game,
           game->font.asFile(),
           text.data(),
           company_screen_layout::titleX,
           company_screen_layout::nameTop,
           company_screen_id::white);

    for (int i = 0; i < 4; i++)
    {
        panel(game,
              company,
              i,
              company_screen_layout::cardLeft + (company_screen_layout::cardPitch * (i / 2)),
              company_screen_layout::cardTop + (company_screen_layout::rowPitch * (i % 2)));
    }

    panel(game, company, -1, company_screen_layout::candidateX, company_screen_layout::candidateY);

    if (companyScreen->preview_cleared && (companyScreen->count != 0) && (game->setup.update.start() == game->setup.started))
    {
        fill(surface,
             Rect{
                 .x = company_screen_layout::imageX,
                 .y = company_screen_layout::imageY,
                 .w = company_screen_layout::imageWidth,
                 .h = company_screen_layout::imageHeight,
             },
             0);
    }

    blit(surface, &companyScreen->costImage, 0, company_screen_layout::candidateX, company_screen_layout::costY, false);
    text::write(text, "Resources: %d", game->setup.resourcePoints.at(quickBattleSetup->player));
    centre(game,
           game->font.asFile(),
           text.data(),
           company_screen_layout::costCentre,
           company_screen_layout::costBaseline,
           quick_battle_ui::light);
    const bool focus = (quickBattleSetup->focus == company_screen_id::listControl) && (game->screen == Screen::CompanyScreen);
    /* The list shrinks to whole rows but the scrollbar keeps its 149-pixel extent. Its frame
       overlaps the outer bevel when only the rows are repainted. */
    drawCompanyScreenControls(game, quickBattleSetup, companyScreen, surface, focus);

    const int line = ork ? 460 : 457;

    if (game->session.strategicMap && ((*quickBattleSetup->hint.data()) == 0))
    {
        return;
    }

    fill(surface,
         Rect{
             .x = company_screen_layout::hintLeft,
             .y = line,
             .w = company_screen_layout::hintWidth,
             .h = art::fontHeight(game->font),
         },
         quick_battle_ui::paper);
    paintText(surface,
              game->font.asFile(),
              quickBattleSetup->hint.data(),
              company_screen_layout::hintLeft,
              line,
              quick_battle_ui::light);
}

namespace
{

void selectCard(Game * game, int index, bool page)
{
    CompanyScreen * companyScreen = &game->quickBattleSetup->companyScreen;

    if (companyScreen->count == 0)
    {
        return;
    }

    index = std::max(index, 0);

    if (index >= companyScreen->count)
    {
        index = companyScreen->count - 1;
    }

    companyScreen->list_selected = true;

    if (companyScreen->index != index)
    {
        companyScreen->preview_cleared = false;
    }

    if ((index < companyScreen->first) || (index >= companyScreen->first + company_screen_id::visible))
    {
        companyScreen->first += index - companyScreen->index;
        companyScreen->repaint_list = true;
    }
    else if (page)
    {
        companyScreen->repaint_list = false;
    }

    companyScreen->index = index;

    companyScreen->first = std::min(index, companyScreen->first);

    if (index >= companyScreen->first + company_screen_id::visible)
    {
        companyScreen->first = index - company_screen_id::visible + 1;
    }

    companyScreen->first = std::min(companyScreen->first, companyScreen->count - company_screen_id::visible);

    companyScreen->first = std::max(companyScreen->first, 0);
}

/* Charge half the sum of the missing units' individual costs, even for mixed detachments
   or gaps in the survival mask. */
void quoteRepair(Game * game, int detachmentSlot)
{
    const int detachment = shortage(game, detachmentSlot);

    if (detachment < 0)
    {
        return;
    }

    const DetachmentCard * card = game->session.armies.front().cards.at(detachment);
    const unsigned live = game->session.armies.front().roster.live.at(detachment);
    int total = 0;

    for (int j = 0; j < card->count; j++)
    {
        if ((live & regiment_record::unitBit(j)) == 0U)
        {
            total += card->unitTypes.at(j)->cost;
        }
    }

    const int cost = total / 2;

    if (cost <= 0)
    {
        return;
    }

    auto * quickBattleSetup = game->quickBattleSetup.get();
    const bool enough = cost <= game->setup.resourcePoints.front();
    std::array<char, company_screen_layout::captionBytes> text{};

    if (!message(quickBattleSetup->companyScreen.strings,
                 enough ? company_screen_layout::confirmMessage : company_screen_layout::insufficientMessage,
                 text.data(),
                 sizeof text))
    {
        return;
    }

    char * token = strstr(text.data(), "%d");

    if (token == nullptr)
    {
        return;
    }

    *token = 0;
    text::write(quickBattleSetup->prompt, "%s%d%s", text.data(), cost, &text.at(static_cast<size_t>(token - text.data()) + 2));

    if (!layoutPrompt(game, quickBattleSetup->prompt.data()))
    {
        return;
    }

    quickBattleSetup->companyScreen.repairDetachment = detachment;
    quickBattleSetup->companyScreen.repairCost = cost;
    game->focus = 0;
    game->screen = enough ? Screen::RepairQuote : Screen::EmptyArmy;

    if (!enough)
    {
        game->answers.front().rect.x = (canvas::width - game->answers.front().rect.w) / 2;
    }
}

} // namespace

void confirmRepair(Game * game, bool accept)
{
    CompanyScreen * companyScreen = &game->quickBattleSetup->companyScreen;

    if (accept)
    {
        const int i = companyScreen->repairDetachment;
        RegimentRoster * army = &game->session.armies.front().roster;
        army->strength.at(i) = game->session.armies.front().cards.at(i)->count;
        army->hasMissingUnits.at(i) = 0U;
        army->live.at(i) = regiment_record::liveUnits(army->strength.at(i));
        game->setup.resourcePoints.front() -= companyScreen->repairCost;
        army->resourcePoints = game->setup.resourcePoints.front();
        companyScreen->preview_cleared = true;

        hint(game, company_screen_id::detachment + game->session.armies.front().detachmentSlots.at(i) - 1);
    }

    game->screen = Screen::CompanyScreen;
}

/* The Codex borrows the setup screen and the sprite page cache. A
   second hot-seat editor may already own one deployed army's sheets. */
namespace
{

void openCard(Game * game, const DetachmentCard * card)
{
    CompanyScreen * companyScreen = &game->quickBattleSetup->companyScreen;

    if (((card != nullptr) && (card->count == 0)) || companyScreen->parent)
    {
        return;
    }

    companyScreen->parent.reset(new (std::nothrow) Setup{});

    if (!companyScreen->parent)
    {
        return;
    }

    game->setup.update.cancel();
    *companyScreen->parent = std::move(game->setup);
    game->setup = Setup{};
    companyScreen->pages = std::move(game->session.view.pages);
    companyScreen->sheets = std::move(game->session.view.sheets);
    companyScreen->codex_unit =
        (card == nullptr) || (card->key / company_screen_layout::classStride % company_screen_layout::decimalBase == 2)
            ? nullptr
            : card->unitTypes.front();
    openSetup(game, Screen::Codex);

    // The cursor is already inside the newly opened window. A control
    // under it takes focus; empty background keeps the initial selection.
    if (game->screen == Screen::Codex)
    {
        const int focus = game->setup.focus;
        setupInput(game, Input{.type = EventType::Move, .x = game->x, .y = game->y});

        if (game->setup.focus == 0)
        {
            game->setup.focus = focus;
        }
    }
}

} // namespace

bool closeCompanyScreenCodex(Game * game)
{
    if (!game->quickBattleSetup || !game->quickBattleSetup->companyScreen.parent)
    {
        return false;
    }

    CompanyScreen * companyScreen = &game->quickBattleSetup->companyScreen;
    freePages(&game->session);
    freeSetup(&game->setup);
    game->session.view.pages = std::move(companyScreen->pages);
    game->session.view.sheets = std::move(companyScreen->sheets);
    game->setup = std::move(*companyScreen->parent);
    companyScreen->parent.reset();
    companyScreen->repaint_list = true;
    game->timers.schedule(game->setup.update, companyScreen, company_screen_layout::refreshMs, game->now);
    game->screen = Screen::CompanyScreen;
    game->pressed = 0;
    game->quickBattleSetup->focus = hitControl(game, game->x, game->y);
    hint(game, game->quickBattleSetup->focus);
    return true;
}

namespace
{

void inspectCandidate(Game * game, const QuickBattleSetup & quickBattleSetup)
{
    const auto & companyScreen = quickBattleSetup.companyScreen;
    const auto & cards = quickBattleSetup.companies.at(quickBattleSetup.companySlot).cards;
    const auto * const first = std::ranges::find_if(cards, [](const auto * card) { return card != nullptr; });
    const auto * fallback = first == cards.end() ? nullptr : *first;
    openCard(game, companyScreen.count > 0 ? companyScreen.cards.at(companyScreen.index) : fallback);
}

void command(Game * game, int id)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    CompanyScreen * companyScreen = &quickBattleSetup->companyScreen;

    if (id == company_screen_id::codexButton)
    {
        inspectCandidate(game, *quickBattleSetup);
    }
    else if ((id >= company_screen_id::repair) && (id < company_screen_id::repair + 4))
    {
        quoteRepair(game, id - company_screen_id::repair);
    }
    else if (id == quick_battle_ui::done)
    {
        clickSound(game);
        acceptArmy(game);
    }
    else if (id == company_screen_id::returnArmy)
    {
        game->setup.update.cancel();
        companyScreen->active = false;
        game->session.resourcePoints = game->setup.resourcePoints.at(quickBattleSetup->player);
        quickBattleSetup->focus = quick_battle_ui::add;
        quickBattleSetup->hint.front() = 0;
        game->screen = Screen::Army;
    }
    else if ((id == company_screen_id::previous) || (id == company_screen_id::next))
    {
        const int companySlot = neighbour(quickBattleSetup, id);

        if (companySlot < 0)
        {
            if (game->session.strategicMap && layoutPrompt(game, game->disabled.data()))
            {
                text::write(quickBattleSetup->prompt, "%s", game->disabled.data());
                game->answers.front().rect.x = (canvas::width - game->answers.front().rect.w) / 2;
                game->focus = 0;
                game->screen = Screen::Disabled;
            }

            return;
        }

        selectRosterCompany(game, companySlot);
        filterCompanyScreen(game, false);
    }
    else if (((id == company_screen_id::buy) || (id == company_screen_id::listControl)) && (companyScreen->count != 0))
    {
        const int error = buyCard(game, companyScreen->cards.at(companyScreen->index));

        if (error == 0)
        {
            filterCompanyScreen(game, true);
        }
        else if (message(companyScreen->strings, error, quickBattleSetup->prompt.data(), sizeof quickBattleSetup->prompt) &&
                 layoutPrompt(game, quickBattleSetup->prompt.data()))
        {
            game->answers.front().rect.x = (canvas::width - game->answers.front().rect.w) / 2;
            game->focus = 0;
            game->screen = Screen::EmptyArmy;
        }
    }
    else if ((id >= company_screen_id::detachment) && (id < company_screen_id::buy))
    {
        Company * company = &quickBattleSetup->companies.at(quickBattleSetup->companySlot);

        if (company->cards.at(id - company_screen_id::detachment) == nullptr)
        {
            company->current = 0;
        }
        else
        {
            openCard(game, company->cards.at(id - company_screen_id::detachment));
        }
    }
}

} // namespace

namespace
{

void pressCompanyScreenControl(Game * game, Input input, const CompanyScreen * companyScreen, int id)
{
    if (input.type == EventType::Down)
    {
        game->pressed = id;

        if (id == company_screen_id::listControl)
        {
            if (input.x < company_screen_layout::scrollX)
            {
                selectCard(game,
                           companyScreen->first + ((input.y - company_screen_layout::listY) / company_screen_id::rowHeight),
                           false);
            }
            else
            {
                scroll_bar::press(*game,
                                  company_screen_layout::bar,
                                  companyScreen->index,
                                  companyScreen->count,
                                  company_screen_id::visible,
                                  [](Game & owner, int index)
                                  { selectCard(&owner, index, abs(owner.scrollHold.step) == company_screen_id::visible); });
            }
        }
    }
    else if (input.type == EventType::Up)
    {
        if ((id != 0) && (id != company_screen_id::listControl) && (id == game->pressed))
        {
            command(game, id);
        }

        game->pressed = 0;
    }
}

} // namespace

void companyScreenInput(Game * game, Input input)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    CompanyScreen * companyScreen = &quickBattleSetup->companyScreen;

    if (input.type == EventType::Key)
    {
        auto & letters = companyScreen->paladinLetters;
        if (input.controlHeld)
        {
            constexpr std::string_view code = "paladin";
            letters = input.key == code.at(letters) ? letters + 1 : static_cast<unsigned>(input.key == code.front());
            if (letters == code.size())
            {
                letters = 0;
                game->specialUnits = !game->specialUnits;
                refreshCompanyScreen(game);
            }
            return;
        }

        letters = 0;
        switch (input.key)
        {
            case key_code::keyUp:
                selectCard(game, companyScreen->index - 1, false);
                break;

            case key_code::keyDown:
                selectCard(game, companyScreen->index + 1, false);
                break;

            case key_code::keyHome:
                selectCard(game, 0, false);
                break;

            case key_code::keyEnd:
                selectCard(game, companyScreen->count - 1, false);
                break;

            case key_code::enter:
                command(game, quickBattleSetup->focus);
                break;

            case 'b':
                command(game, company_screen_id::previous);
                break;

            case 'n':
                command(game, company_screen_id::next);
                break;

            case 'd':
                command(game, quick_battle_ui::done);
                break;

            case 'r':
                command(game, company_screen_id::returnArmy);
                break;

            case 'e':
                command(game, company_screen_id::codexButton);
                break;

            default:
                if ((input.key >= '1') && (input.key <= '4'))
                {
                    command(game, company_screen_id::detachment + input.key - '1');
                }
        }

        return;
    }

    game->x = input.x;
    game->y = input.y;
    const int id = hitControl(game, input.x, input.y);
    hint(game, id);

    if (binary::masked(input.key, cursor_button::cursorRight) != 0)
    {
        if (input.type == EventType::Down)
        {
            game->pressed = -id;
        }

        if (input.type == EventType::Up)
        {
            const bool activate = game->pressed == -id;
            game->pressed = 0;

            if (activate && (id >= company_screen_id::detachment) && (id < company_screen_id::buy))
            {
                openTransferScreen(game, id - company_screen_id::detachment);
            }
        }

        return;
    }

    if ((id != 0) &&
        (((id != company_screen_id::previous) && (id != company_screen_id::next)) || (neighbour(quickBattleSetup, id) >= 0)))
    {
        quickBattleSetup->focus = id;
    }

    pressCompanyScreenControl(game, input, companyScreen, id);
}
