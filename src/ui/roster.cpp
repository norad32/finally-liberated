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
#include <utility>

namespace roster_layout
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
constexpr int candidateSlot = 4;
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

} // namespace roster_layout

namespace roster_id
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

} // namespace roster_id

void freeRoster(Roster * roster)
{
    *roster = Roster{};
}

namespace
{

bool loadRoster(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Roster * roster = &quickBattleSetup->roster;
    const char * root = game->root;
    const bool ork = game->session.armyType == army_type::ork;
    Rect area{};
    roster->strings = resource(quickBattleSetup->resources.asFile(), "DetchStr");
    roster->cards.allocate(game->catalogue.detachmentCardCount);
    roster->previews.allocate(roster_layout::candidateSlot + 1);
    game->setup.plane.allocate(size_t{roster_layout::imageWidth} * roster_layout::imageHeight);
    roster->controls_count = ork ? roster_layout::orkCards : roster_layout::imperialCards;
    return roster->cards && roster->previews && game->setup.plane && !roster->strings.failed &&
           readAsset(root, "set.muk", &game->setup.sets) &&
           readControls(roster->controls.data(),
                        &area,
                        root,
                        resource(quickBattleSetup->resources.asFile(), ork ? "OrkDtchScrn" : "ImpDtchScrn"),
                        roster->controls_count) &&
           imageLoad(root, ork ? "tga/oc1.tga" : "tga/ic1.tga", &roster->background, true) &&
           imageLoad(root, ork ? "bin/odtchbox.img" : "bin/idtchbox.img", &roster->box, false) &&
           imageLoad(root, ork ? "bin/odchbxdk.img" : "bin/idchbxdk.img", &roster->empty, false) &&
           imageLoad(root, ork ? "bin/odtchhdr.img" : "bin/idtchhdr.img", &roster->banner, false) &&
           imageLoad(root, ork ? "bin/odtchrc.img" : "bin/idtchrc.img", &roster->costImage, false);
}

bool costOrder(const DetachmentCard * card, const DetachmentCard * b)
{
    return card->cost == b->cost ? card->key < b->key : card->cost < b->cost;
}

bool isAvailable(const Session & session, const Company & company, const DetachmentCard * item)
{
    if (session.strategicMap)
    {
        const auto index = static_cast<unsigned>(item->key - roster_layout::firstImperial);
        return (index < roster_layout::armyTypeStride) && (session.unlocks.at(index) != 0U);
    }

    // Commissars and War Bosses leave the purchase list until their slot is vacated.
    return ((item->flags & roster_layout::reservedCardFlags) == 0U) || !std::ranges::contains(company.cards, item);
}

void collectRosterCards(const Game * game, bool narrow, Roster * roster, const Company * company)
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

    const DetachmentCard * old = narrow && (roster->count != 0) ? roster->cards.at(roster->index) : nullptr;
    const size_t count = narrow ? static_cast<size_t>(roster->count) : game->catalogue.detachmentCardCount;
    roster->count = roster->index = roster->first = 0;

    for (size_t i = 0; i < count; i++)
    {
        const DetachmentCard * item =
            narrow ? roster->cards.at(i)
                   : &storage::at(std::span{game->catalogue.detachmentCards, game->catalogue.detachmentCardCount}, i);

        if ((item->key == roster_layout::imperialException) || (item->key == roster_layout::orkException) || (item->count == 0))
        {
            continue;
        }

        if ((item->key / roster_layout::armyTypeStride == roster_layout::orkFamily) !=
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
            roster->index = roster->count;
        }

        roster->cards.at(roster->count++) = item;
    }

    if (!narrow)
    {
        std::ranges::sort(roster->cards.view().first(roster->count), costOrder);
    }
}

/* Combine the two masks separately. After a purchase, narrow existing rows by class
   without moving the cursor. */
void filterRoster(const Game * game, bool narrow)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Roster * roster = &quickBattleSetup->roster;
    const Company * company = &quickBattleSetup->companies.at(quickBattleSetup->slot);
    collectRosterCards(game, narrow, roster, company);

    // Rebinding the list starts the candidate in phase with a new purchase,
    // even when the same card remains selected.
    roster->previews.at(roster_layout::candidateSlot).unitType = nullptr;

    if (roster->index >= roster_id::visible)
    {
        roster->first = roster->index < roster->count - roster_id::visible ? roster->index : roster->count - roster_id::visible;
    }

    roster->repaint_list = narrow;
}

int neighbour(const QuickBattleSetup * quickBattleSetup, int id)
{
    const int step = id == roster_id::previous ? -1 : 1;

    for (int i = quickBattleSetup->slot + step; (i >= 0) && (i < 4); i += step)
    {
        if (quickBattleSetup->companies.at(i).companyCommander != nullptr)
        {
            return i;
        }
    }

    return -1;
}

int shortage(const Game * game, int slot);

int hitControl(const Game * game, int x, int y)
{
    const Roster * roster = &game->quickBattleSetup->roster;

    for (int i = 0; i < roster->controls_count; i++)
    {
        const OptionControl * c = &roster->controls.at(i);
        const Rect rect = c->rect;

        if ((x < rect.x) || (x >= rect.x + rect.w) || (y < rect.y) || (y >= rect.y + rect.h))
        {
            continue;
        }

        // A repair marker overlays its detachment card. Once replenished,
        // the hidden control must let the same click reach the card below.
        if ((c->id >= roster_id::repair) && (c->id < roster_id::repair + 4) && (shortage(game, c->id - roster_id::repair) < 0))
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

    if ((id >= roster_id::detachment) && (id < roster_id::buy))
    {
        id = (game->session.strategicMap ? roster_id::detachment : roster_layout::quickBattleMessage) +
             ((quickBattleSetup->companies.at(quickBattleSetup->slot).cards.at(id - roster_id::detachment) == nullptr) ? 1 : 0);
    }
    else if ((id >= roster_id::repair) && (id < roster_id::repair + 4))
    {
        id = roster_id::repair;
    }

    quickBattleSetup->hint.front() = 0;

    if (id != 0)
    {
        message(quickBattleSetup->roster.strings, id, quickBattleSetup->hint.data(), sizeof quickBattleSetup->hint);
    }
}

} // namespace

void refreshRoster(Game * game)
{
    Roster * roster = &game->quickBattleSetup->roster;
    filterRoster(game, false);
    roster->repaint_list = true;
    hint(game, hitControl(game, game->x, game->y));
}

void openRoster(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Roster * roster = &quickBattleSetup->roster;

    if (!roster->cards && !loadRoster(game))
    {
        freeRoster(roster);
        game->screen = Screen::Army;
        text::write(quickBattleSetup->hint, "%s", "Cannot load the detachment editor.");
        return;
    }

    selectRosterCompany(game, quickBattleSetup->slot);
    filterRoster(game, false);
    quickBattleSetup->focus = hitControl(game, game->x, game->y);
    hint(game, quickBattleSetup->focus);

    if (game->session.strategicMap && (quickBattleSetup->focus == 0))
    {
        quickBattleSetup->focus = roster_id::listControl;
    }

    roster->list_selected = !game->session.strategicMap;
    roster->active = true;
    game->screen = Screen::Roster;
    game->setup.started = game->now;
    game->timers.schedule(game->setup.update, roster, roster_layout::refreshMs, game->now);
}

namespace
{

void restrictions(Game * game, const CompanyCommander * companyCommander, int slot, int x, int y)
{
    static constexpr std::array<uint32_t, 26> masks = {
        {
            1, 2, 4, 7, 16, 32, 255, 8, 64, 256, 512, 1024, 2048, 3840, 1, 2, 16, 8, 4, 32, 128, 64, 12, 136, 140, 48,
        },
    };
    const Reader table = game->quickBattleSetup->roster.strings;
    std::array<char, quick_battle_ui::lineBytes> label{};

    for (int i = 0; i < roster_layout::labelCount; i++)
    {
        const uint32_t mask = i < 14 ? companyCommander->nationality.at(slot) : companyCommander->category.at(slot);

        if ((mask == (masks.at(i) << binary::wordBits)) &&
            message(table, roster_layout::firstLabel + i, label.data(), sizeof label))
        {
            centre(game,
                   game->font.asFile(),
                   label.data(),
                   x + roster_layout::cardCentre,
                   y + (i < roster_layout::secondLabel ? roster_layout::firstLabelY : roster_layout::secondLabelY),
                   quick_battle_ui::light);
        }
    }

    if ((companyCommander->category.at(slot) == UINT32_MAX) &&
        message(table, roster_layout::lastLabel, label.data(), sizeof label))
    {
        centre(game,
               game->font.asFile(),
               label.data(),
               x + roster_layout::cardCentre,
               y + roster_layout::secondLabelY,
               quick_battle_ui::light);
    }
}

int shortage(const Game * game, int slot)
{
    const Session * session = &game->session;

    if (session->strategicMap)
    {
        for (int i = 0; (i < board::detachmentSlots) && (session->armies.front().cards.at(i) != nullptr); i++)
        {
            if (std::cmp_equal(session->armies.front().company.at(i), game->quickBattleSetup->slot) &&
                (session->armies.front().slots.at(i) == slot + 1) &&
                (session->armies.front().roster.hasMissingUnits.at(i) != 0U))
            {
                return i;
            }
        }
    }

    return -1;
}

void drawCardPreview(Game * game, int slot, const UnitType * unitType)
{
    const uint32_t tick = game->setup.update.start();

    if (tick == game->setup.started)
    {
        return;
    }

    auto & roster = game->quickBattleSetup->roster;
    const bool candidate = slot == roster_layout::candidateSlot;
    auto & image = roster.previews.at(slot);

    if (image.unitType != unitType)
    {
        // Keep the first hot-seat player's deployment pages alive while browsing the second army.
        roster.previewPages.swap(game->session.view.pages);
        art::loadPreview(game, image, unitType);
        roster.previewPages.swap(game->session.view.pages);
        image.started = tick;
    }

    const Rect bounds{
        .x = candidate ? roster_layout::imageX : roster_layout::imageLeft + (roster_layout::cardPitch * (slot / 2)),
        .y = candidate ? roster_layout::imageY : roster_layout::imageTop + (roster_layout::rowPitch * (slot % 2)),
        .w = roster_layout::imageWidth,
        .h = roster_layout::imageHeight,
    };
    const int anchor = slot < 2 ? roster_layout::leftAnchor : roster_layout::rightAnchor;
    art::drawPreview(game, image, bounds, candidate ? roster_layout::candidateAnchor : anchor, candidate ? 1 : 0, tick);
}

void panel(Game * game, const Company * company, int j, int x, int y)
{
    Roster * roster = &game->quickBattleSetup->roster;
    const bool candidate = j < 0;
    const DetachmentCard * card = nullptr;

    if (candidate)
    {
        card = roster->count != 0 ? roster->cards.at(roster->index) : nullptr;
    }
    else
    {
        card = company->cards.at(j);
    }

    Surface * surface = &game->surface;
    blit(surface, (card != nullptr) ? &roster->box : &roster->empty, 0, x, y, false);
    const int slot = candidate ? roster_layout::candidateSlot : j;

    if (card == nullptr)
    {
        roster->previews.at(slot).unitType = nullptr;

        if (candidate)
        {
            return;
        }

        if (std::cmp_equal(j, company->current))
        {
            fill(surface, Rect{.x = x, .y = y, .w = roster_layout::cardWidth, .h = 1}, quick_battle_ui::highlight);
            fill(surface, Rect{.x = x, .y = y, .w = 1, .h = roster_layout::cardHeight}, quick_battle_ui::highlight);
            fill(surface,
                 Rect{.x = x + roster_layout::cardRight, .y = y, .w = 1, .h = roster_layout::cardHeight},
                 quick_battle_ui::highlight);
            fill(surface,
                 Rect{.x = x, .y = y + roster_layout::cardBottom, .w = roster_layout::cardWidth, .h = 1},
                 quick_battle_ui::highlight);
        }

        restrictions(game, company->companyCommander, j, x, y);
        return;
    }

    drawCardPreview(game, slot, card->unitTypes.front());
    const File font = game->setup.small_font.asFile();
    std::array<char, roster_layout::labelBytes> text{};

    if (!candidate)
    {
        text::write(text, "Detachment %d", static_cast<int8_t>(company->serial.at(j)));
        centre(game, font, text.data(), x + roster_layout::cardCentre, y + 3, roster_layout::titleColour);
        centre(game,
               font,
               company->detachmentCommanders.at(j).data(),
               x + roster_layout::cardCentre,
               y + roster_layout::descriptionTop,
               roster_id::white);
    }

    centre(game,
           font,
           card->name.data(),
           x + roster_layout::cardCentre,
           y + (candidate ? roster_layout::candidateNameY : roster_layout::nameY),
           roster_id::white);
    centre(game,
           font,
           card->category.data(),
           x + roster_layout::cardCentre,
           y + (candidate ? roster_layout::candidateCategoryY : roster_layout::categoryY),
           roster_id::white);

    for (int k = 0; k < 2; k++)
    {
        icon(game,
             game->card_icons.asImage(),
             card->icons.at(k) / roster_layout::iconBytes,
             x + roster_layout::iconLeft + (roster_layout::iconPitch * k),
             y + roster_layout::iconTop);
    }

    icon(game,
         game->unit_icons.asImage(),
         card->unitTypes.front()->icon / roster_layout::iconBytes,
         x + roster_layout::lastIcon,
         y + roster_layout::iconTop);
    const int detachment = candidate ? -1 : shortage(game, j);

    if (detachment >= 0)
    {
        text::write(text, "%u of %d", game->session.armies.front().roster.strength.at(detachment), card->count);
        centre(game, font, text.data(), x + roster_layout::shortCountX, y + roster_layout::iconTop, roster_id::white);
    }
    else
    {
        text::write(text, "%d", card->count);
        centre(game,
               font,
               text.data(),
               x + roster_layout::countX,
               y + (candidate ? roster_layout::candidateCountY : roster_layout::iconTop),
               roster_id::white);
    }
}

void cardRow(Game * game, const DetachmentCard * card, int x, int y, bool selected)
{
    Surface * surface = &game->surface;
    const File font = game->setup.small_font.asFile();
    const int ink = selected ? static_cast<int>(quick_battle_ui::light) : roster_id::white;
    fill(surface,
         Rect{.x = x, .y = y, .w = roster_layout::entryEdge, .h = roster_layout::entryHeight},
         roster_layout::entryFill);
    fill(surface, Rect{.x = x, .y = y, .w = roster_layout::entryWidth, .h = 1}, roster_layout::entryHighlight);
    fill(surface, Rect{.x = x, .y = y, .w = 1, .h = roster_layout::entryIconTop}, roster_layout::entryHighlight);
    fill(surface,
         Rect{.x = x + roster_layout::entryEdge, .y = y, .w = 1, .h = roster_layout::entryIconTop},
         roster_layout::entryShadow);
    fill(surface,
         Rect{.x = x, .y = y + roster_layout::entryHeight, .w = roster_layout::entryWidth, .h = 1},
         roster_layout::entryShadow);
    centre(game,
           font,
           card->name.data(),
           x + roster_layout::entryCentre,
           y + (((*card->category.data()) != 0) ? 3 : roster_layout::singleLine),
           ink);
    centre(game, font, card->category.data(), x + roster_layout::entryCentre, y + roster_layout::entrySecondLine, ink);
    icon(game,
         game->card_icons.asImage(),
         card->icons.front() / roster_layout::iconBytes,
         x + 4,
         y + roster_layout::entryIconTop);
    icon(game,
         game->card_icons.asImage(),
         card->icons.at(1) / roster_layout::iconBytes,
         x + roster_layout::secondIcon,
         y + roster_layout::entryIconTop);
    std::array<char, roster_layout::fieldBytes> text{};
    text::write(text, "Cost:  %d", card->cost);
    centre(game, font, text.data(), x + roster_layout::entryCentre, y + roster_layout::entryDetail, roster_id::white);

    if (card->cost > game->setup.resourcePoints.at(game->quickBattleSetup->player))
    {
        for (int j = y; j < y + roster_id::rowHeight; j++)
        {
            for (int i = x; i < x + roster_layout::shadeWidth; i++)
            {
                surface->pixels.at(j).at(i) = binary::masked((surface->pixels.at(j).at(i) >> 1U), palette::halfMask);
            }
        }
    }
}

void drawRosterControls(Game * game, const QuickBattleSetup * quickBattleSetup, Roster * roster, Surface * surface, bool focus)
{
    const Rect list = {.x = 433, .y = 12, .w = 180, .h = 150};
    const bool rowsOnly = roster->repaint_list && ((game->screen == Screen::Roster) || game->session.strategicMap);

    if (rowsOnly)
    {
        bevel(surface, list, 1, focus);
    }

    fill(surface, list, roster->controls.front().paper);

    for (int i = roster->first;
         (game->screen != Screen::OptionalWeapons) && (i < roster->count) && (i < roster->first + roster_id::visible);
         i++)
    {
        const int y = list.y + ((i - roster->first) * roster_id::rowHeight);
        fill(surface,
             Rect{.x = list.x, .y = y, .w = list.w - roster_layout::scrollWidth, .h = roster_id::rowHeight},
             quick_battle_ui::paper);
        cardRow(game,
                roster->cards.at(i),
                list.x,
                y,
                (i == roster->index) && (quickBattleSetup->focus == roster_id::listControl) && roster->list_selected);
    }

    bevel(surface, roster_layout::bar, 1, focus);
    scroll_bar::draw(*game,
                     game->setup.scroll,
                     roster_layout::bar,
                     game->screen == Screen::OptionalWeapons ? 0 : roster->index,
                     roster->count,
                     focus);

    if (!rowsOnly)
    {
        bevel(surface, list, 1, focus);
    }

    for (int i = 0; i < roster->controls_count; i++)
    {
        const OptionControl * button = &roster->controls.at(i);
        const int id = button->id;

        if (button->type != roster_layout::buttonType)
        {
            continue;
        }

        if ((id >= roster_id::repair) && (id < roster_id::repair + 4))
        {
            if (shortage(game, id - roster_id::repair) >= 0)
            {
                blit(surface, &button->art, 0, button->rect.x, button->rect.y, false);
            }

            continue;
        }

        const int state = game->pressed == id ? 2 : static_cast<int>(quickBattleSetup->focus == id);
        int frame = game->screen != Screen::Roster ? 0 : state;

        if (((id == roster_id::previous) || (id == roster_id::next)) && (neighbour(quickBattleSetup, id) < 0))
        {
            frame = 3;
        }

        blit(surface, &button->art, frame, button->rect.x, button->rect.y, true);
    }
}

} // namespace

void drawRoster(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Roster * roster = &quickBattleSetup->roster;
    const Company * company = &quickBattleSetup->companies.at(quickBattleSetup->slot);
    Surface * surface = &game->surface;
    const bool ork = game->session.armyType == army_type::ork;
    blit(surface, &roster->background, 0, 0, 0, false);
    blit(surface, &roster->banner, 0, roster_layout::cardLeft, roster_layout::bannerY, true);
    std::array<char, roster_layout::captionBytes> text{};
    std::array<char, roster_layout::fieldBytes> rank{};
    const int level = company->companyCommander->rank;

    if (message(quickBattleSetup->strings,
                (ork ? roster_layout::orkRank : roster_layout::imperialRank) +
                    (level >= roster_layout::rankLimit ? 4 : level / 2),
                rank.data(),
                sizeof rank))
    {
        text::write(text, "%s %s", rank.data(), company->companyCommander->name.data());
        centre(game, game->font.asFile(), text.data(), roster_layout::titleX, roster_layout::rankTop, roster_id::white);
    }

    companyTitle(game, quickBattleSetup->slot, text.data(), sizeof text);
    centre(game, game->font.asFile(), text.data(), roster_layout::titleX, roster_layout::nameTop, roster_id::white);

    for (int i = 0; i < 4; i++)
    {
        panel(game,
              company,
              i,
              roster_layout::cardLeft + (roster_layout::cardPitch * (i / 2)),
              roster_layout::cardTop + (roster_layout::rowPitch * (i % 2)));
    }

    panel(game, company, -1, roster_layout::candidateX, roster_layout::candidateY);

    if (roster->preview_cleared && (roster->count != 0) && (game->setup.update.start() == game->setup.started))
    {
        fill(surface,
             Rect{
                 .x = roster_layout::imageX,
                 .y = roster_layout::imageY,
                 .w = roster_layout::imageWidth,
                 .h = roster_layout::imageHeight,
             },
             0);
    }

    blit(surface, &roster->costImage, 0, roster_layout::candidateX, roster_layout::costY, false);
    text::write(text, "Resources: %d", game->setup.resourcePoints.at(quickBattleSetup->player));
    centre(
        game, game->font.asFile(), text.data(), roster_layout::costCentre, roster_layout::costBaseline, quick_battle_ui::light);
    const bool focus = (quickBattleSetup->focus == roster_id::listControl) && (game->screen == Screen::Roster);
    /* The list shrinks to whole rows but the scrollbar keeps its 149-pixel extent. Its frame
       overlaps the outer bevel when only the rows are repainted. */
    drawRosterControls(game, quickBattleSetup, roster, surface, focus);

    const int line = ork ? 460 : 457;

    if (game->session.strategicMap && ((*quickBattleSetup->hint.data()) == 0))
    {
        return;
    }

    fill(surface,
         Rect{.x = roster_layout::hintLeft, .y = line, .w = roster_layout::hintWidth, .h = art::fontHeight(game->font)},
         quick_battle_ui::paper);
    paintText(
        surface, game->font.asFile(), quickBattleSetup->hint.data(), roster_layout::hintLeft, line, quick_battle_ui::light);
}

namespace
{

void selectCard(Game * game, int index, bool page)
{
    Roster * roster = &game->quickBattleSetup->roster;

    if (roster->count == 0)
    {
        return;
    }

    index = std::max(index, 0);

    if (index >= roster->count)
    {
        index = roster->count - 1;
    }

    roster->list_selected = true;

    if (roster->index != index)
    {
        roster->preview_cleared = false;
    }

    if ((index < roster->first) || (index >= roster->first + roster_id::visible))
    {
        roster->first += index - roster->index;
        roster->repaint_list = true;
    }
    else if (page)
    {
        roster->repaint_list = false;
    }

    roster->index = index;

    roster->first = std::min(index, roster->first);

    if (index >= roster->first + roster_id::visible)
    {
        roster->first = index - roster_id::visible + 1;
    }

    roster->first = std::min(roster->first, roster->count - roster_id::visible);

    roster->first = std::max(roster->first, 0);
}

/* Charge half the sum of the missing units' individual costs, even for mixed detachments
   or gaps in the survival mask. */
void quoteRepair(Game * game, int slot)
{
    const int detachment = shortage(game, slot);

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
    std::array<char, roster_layout::captionBytes> text{};

    if (!message(quickBattleSetup->roster.strings,
                 enough ? roster_layout::confirmMessage : roster_layout::insufficientMessage,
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

    quickBattleSetup->roster.repairDetachment = detachment;
    quickBattleSetup->roster.repairCost = cost;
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
    Roster * roster = &game->quickBattleSetup->roster;

    if (accept)
    {
        const int i = roster->repairDetachment;
        RegimentRoster * army = &game->session.armies.front().roster;
        army->strength.at(i) = game->session.armies.front().cards.at(i)->count;
        army->hasMissingUnits.at(i) = 0U;
        army->live.at(i) = regiment_record::liveUnits(army->strength.at(i));
        game->setup.resourcePoints.front() -= roster->repairCost;
        army->resourcePoints = game->setup.resourcePoints.front();
        roster->preview_cleared = true;

        hint(game, roster_id::detachment + game->session.armies.front().slots.at(i) - 1);
    }

    game->screen = Screen::Roster;
}

/* The Codex borrows the setup screen and the sprite page cache. A
   second hot-seat editor may already own one deployed army's sheets. */
namespace
{

void openCard(Game * game, const DetachmentCard * card)
{
    Roster * roster = &game->quickBattleSetup->roster;

    if (((card != nullptr) && (card->count == 0)) || roster->parent)
    {
        return;
    }

    roster->parent.reset(new (std::nothrow) Setup{});

    if (!roster->parent)
    {
        return;
    }

    game->setup.update.cancel();
    *roster->parent = std::move(game->setup);
    game->setup = Setup{};
    roster->pages = std::move(game->session.view.pages);
    roster->sheets = std::move(game->session.view.sheets);
    roster->codex_unit = (card == nullptr) || (card->key / roster_layout::classStride % roster_layout::decimalBase == 2)
                             ? nullptr
                             : card->unitTypes.front();
    openSetup(game, Screen::Codex);

    // The pointer is already inside the newly opened window. A control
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

bool closeRosterCodex(Game * game)
{
    if (!game->quickBattleSetup || !game->quickBattleSetup->roster.parent)
    {
        return false;
    }

    Roster * roster = &game->quickBattleSetup->roster;
    freePages(&game->session);
    freeSetup(&game->setup);
    game->session.view.pages = std::move(roster->pages);
    game->session.view.sheets = std::move(roster->sheets);
    game->setup = std::move(*roster->parent);
    roster->parent.reset();
    roster->repaint_list = true;
    game->timers.schedule(game->setup.update, roster, roster_layout::refreshMs, game->now);
    game->screen = Screen::Roster;
    game->pressed = 0;
    game->quickBattleSetup->focus = hitControl(game, game->x, game->y);
    hint(game, game->quickBattleSetup->focus);
    return true;
}

namespace
{

void inspectCandidate(Game * game, const QuickBattleSetup & quickBattleSetup)
{
    const auto & roster = quickBattleSetup.roster;
    const auto & cards = quickBattleSetup.companies.at(quickBattleSetup.slot).cards;
    const auto * const first = std::ranges::find_if(cards, [](const auto * card) { return card != nullptr; });
    const auto * fallback = first == cards.end() ? nullptr : *first;
    openCard(game, roster.count > 0 ? roster.cards.at(roster.index) : fallback);
}

void command(Game * game, int id)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Roster * roster = &quickBattleSetup->roster;

    if (id == roster_id::codexButton)
    {
        inspectCandidate(game, *quickBattleSetup);
    }
    else if ((id >= roster_id::repair) && (id < roster_id::repair + 4))
    {
        quoteRepair(game, id - roster_id::repair);
    }
    else if (id == quick_battle_ui::done)
    {
        acceptArmy(game);
    }
    else if (id == roster_id::returnArmy)
    {
        game->setup.update.cancel();
        roster->active = false;
        game->session.resourcePoints = game->setup.resourcePoints.at(quickBattleSetup->player);
        quickBattleSetup->focus = quick_battle_ui::add;
        quickBattleSetup->hint.front() = 0;
        game->screen = Screen::Army;
    }
    else if ((id == roster_id::previous) || (id == roster_id::next))
    {
        const int slot = neighbour(quickBattleSetup, id);

        if (slot < 0)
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

        selectRosterCompany(game, slot);
        filterRoster(game, false);
    }
    else if (((id == roster_id::buy) || (id == roster_id::listControl)) && (roster->count != 0))
    {
        const int error = buyCard(game, roster->cards.at(roster->index));

        if (error == 0)
        {
            filterRoster(game, true);
        }
        else if (message(roster->strings, error, quickBattleSetup->prompt.data(), sizeof quickBattleSetup->prompt) &&
                 layoutPrompt(game, quickBattleSetup->prompt.data()))
        {
            game->answers.front().rect.x = (canvas::width - game->answers.front().rect.w) / 2;
            game->focus = 0;
            game->screen = Screen::EmptyArmy;
        }
    }
    else if ((id >= roster_id::detachment) && (id < roster_id::buy))
    {
        Company * company = &quickBattleSetup->companies.at(quickBattleSetup->slot);

        if (company->cards.at(id - roster_id::detachment) == nullptr)
        {
            company->current = 0;
        }
        else
        {
            openCard(game, company->cards.at(id - roster_id::detachment));
        }
    }
}

} // namespace

namespace
{

void pressRosterControl(Game * game, Input input, const Roster * roster, int id)
{
    if (input.type == EventType::Down)
    {
        game->pressed = id;

        if (id == roster_id::listControl)
        {
            if (input.x < roster_layout::scrollX)
            {
                selectCard(game, roster->first + ((input.y - roster_layout::listY) / roster_id::rowHeight), false);
            }
            else
            {
                scroll_bar::press(*game,
                                  roster_layout::bar,
                                  roster->index,
                                  roster->count,
                                  roster_id::visible,
                                  [](Game & owner, int index)
                                  { selectCard(&owner, index, abs(owner.scrollHold.step) == roster_id::visible); });
            }
        }
    }
    else if (input.type == EventType::Up)
    {
        if ((id != 0) && (id != roster_id::listControl) && (id == game->pressed))
        {
            command(game, id);
        }

        game->pressed = 0;
    }
}

} // namespace

void rosterInput(Game * game, Input input)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    const Roster * roster = &quickBattleSetup->roster;

    if (input.type == EventType::Key)
    {
        switch (input.key)
        {
            case key_code::keyUp:
                selectCard(game, roster->index - 1, false);
                break;

            case key_code::keyDown:
                selectCard(game, roster->index + 1, false);
                break;

            case key_code::keyHome:
                selectCard(game, 0, false);
                break;

            case key_code::keyEnd:
                selectCard(game, roster->count - 1, false);
                break;

            case key_code::enter:
                command(game, quickBattleSetup->focus);
                break;

            case 'b':
                command(game, roster_id::previous);
                break;

            case 'n':
                command(game, roster_id::next);
                break;

            case 'd':
                command(game, quick_battle_ui::done);
                break;

            case 'r':
                command(game, roster_id::returnArmy);
                break;

            case 'e':
                command(game, roster_id::codexButton);
                break;

            default:
                if ((input.key >= '1') && (input.key <= '4'))
                {
                    command(game, roster_id::detachment + input.key - '1');
                }
        }

        return;
    }

    game->x = input.x;
    game->y = input.y;
    const int id = hitControl(game, input.x, input.y);
    hint(game, id);

    if (binary::masked(input.key, pointer_button::pointerRight) != 0)
    {
        if (input.type == EventType::Down)
        {
            game->pressed = -id;
        }

        if (input.type == EventType::Up)
        {
            const bool activate = game->pressed == -id;
            game->pressed = 0;

            if (activate && (id >= roster_id::detachment) && (id < roster_id::buy))
            {
                openTransfer(game, id - roster_id::detachment);
            }
        }

        return;
    }

    if ((id != 0) && (((id != roster_id::previous) && (id != roster_id::next)) || (neighbour(quickBattleSetup, id) >= 0)))
    {
        quickBattleSetup->focus = id;
    }

    pressRosterControl(game, input, roster, id);
}
