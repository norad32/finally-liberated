#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include "ui/quick_battle.hpp"
#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>

namespace transfer_screen_layout
{

constexpr int removeMessage = 908;
constexpr int confirmRemoval = 10013;
constexpr int lockedMessage = 914;
constexpr int listType = 6;
constexpr int lastDetachmentSlot = 15;
constexpr int serialLimit = 254;
constexpr int noSpace = 902;
constexpr int locked = 912;
constexpr int incompatibleNationality = 903;
constexpr int wrongClass = 904;
constexpr int scrollWidth = 18;
constexpr int activeRow = 0x3000;
constexpr int textLeft = 24;
constexpr int textTop = 5;
constexpr int imageLeft = 14;
constexpr int imageTop = 39;
constexpr int imageWidth = 156;
constexpr int imageHeight = 78;
constexpr int captionBytes = 48;
constexpr int centre = 90;
constexpr int captionColour = 0x3def;
constexpr int nameTop = 14;
constexpr int categoryTop = 26;
constexpr int descriptionTop = 121;
constexpr int iconBytes = 800;
constexpr int iconsLeft = 5;
constexpr int iconPitch = 25;
constexpr int iconsTop = 176;
constexpr int lastIcon = 155;
constexpr int shortCountLeft = 137;
constexpr int countLeft = 148;
constexpr int buttonType = 7;
constexpr int previewPitch = 65;
constexpr int previewRow = 53;
constexpr int strengthX = 37;
constexpr int emptyX = 32;
constexpr int badgeSize = 20;
constexpr unsigned badgeCount = 8;
constexpr unsigned firstBadge = 0x10000U;

} // namespace transfer_screen_layout

namespace transfer_screen_id
{

constexpr int remove = 222;
constexpr int transferButton = 223;
constexpr int listControl = 997;
constexpr int row = 23;

} // namespace transfer_screen_id

namespace
{

using TransferRecord = std::array<uint8_t, game_limits::detachmentBytes>;

int detachmentCardKey(const TransferRecord & item)
{
    constexpr unsigned byteBits = 8;
    return static_cast<int>(item.at(transfer_record::keyLow) | (unsigned{item.at(transfer_record::keyHigh)} << byteBits));
}

void notice(Game * game, int key)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();

    const Reader strings = quickBattleSetup->companyScreen.active ? quickBattleSetup->companyScreen.strings
                                                                  : resource(quickBattleSetup->resources.asFile(), "RegStr");

    if (!message(strings, key, quickBattleSetup->prompt.data(), sizeof quickBattleSetup->prompt) ||
        !layoutPrompt(game, quickBattleSetup->prompt.data()))
    {
        return;
    }

    game->answers.front().rect.x = (canvas::width - game->answers.front().rect.w) / 2;
    game->focus = game->pressed = 0;
    game->screen = Screen::EmptyArmy;
}

void closeTransferScreen(Game * game)
{
    TransferScreen * transferScreen = &game->quickBattleSetup->companyScreen.transferScreen;
    const bool refresh = transferScreen->wholeCompany && transferScreen->choosing;
    freeControls(transferScreen->controls.data(), transferScreen->count);
    *transferScreen = TransferScreen{};
    game->screen = game->quickBattleSetup->companyScreen.active ? Screen::CompanyScreen : Screen::Army;
    game->pressed = 0;

    if (refresh)
    {
        quickBattleInput(game, Input{.type = EventType::Move, .x = game->x, .y = game->y});
    }
}

void openDialog(Game * game, int transferSlot, bool choosing, bool wholeCompany)
{
    auto & quickBattleSetup = *game->quickBattleSetup;
    TransferScreen & transferScreen = quickBattleSetup.companyScreen.transferScreen;
    transferScreen = TransferScreen{
        .count = choosing && !wholeCompany ? 3 : 4,
        .transferSlot = transferSlot,
        .focus = choosing ? transfer_screen_id::listControl : transfer_screen_id::remove,
        .choosing = choosing,
        .wholeCompany = wholeCompany,
    };
    const char * chooser = wholeCompany ? "CmpTrans" : "DtchTrans";
    const char * name = choosing ? chooser : "ImpRemTrans";
    const Reader dialog = resource(quickBattleSetup.resources.asFile(), name);

    if (!readControls(transferScreen.controls.data(), &transferScreen.bounds, game->root, dialog, transferScreen.count) ||
        (choosing && ((transferScreen.controls.front().type != transfer_screen_layout::listType) ||
                      (transferScreen.controls.front().rect.h < 3 * transfer_screen_id::row))))
    {
        closeTransferScreen(game);
        return;
    }

    fitPanel(&transferScreen.bounds);
    game->screen = choosing ? Screen::TransferCard : Screen::RemoveCard;
}

} // namespace

void transfer_list::openCompany(Game & game, int companySlot)
{
    const auto & session = game.session;
    const bool choosing = game.quickBattleSetup->companies.at(companySlot).companyCommander == nullptr;

    if (!session.strategicMap)
    {
        auto & quickBattleSetup = *game.quickBattleSetup;

        if (!choosing &&
            message(quickBattleSetup.strings,
                    transfer_screen_layout::confirmRemoval,
                    quickBattleSetup.prompt.data(),
                    sizeof quickBattleSetup.prompt) &&
            layoutPrompt(&game, quickBattleSetup.prompt.data()))
        {
            quickBattleSetup.companyScreen.transferScreen.transferSlot = companySlot;
            game.focus = 0;
            game.screen = Screen::RemoveCard;
        }

        return;
    }

    if (choosing && session.transferList.records.empty())
    {
        return;
    }

    for (int i = 0; (i < board::detachmentSlots) && (session.armies.front().cards.at(i) != nullptr); i++)
    {
        if (std::cmp_not_equal(session.armies.front().company.at(i), companySlot))
        {
            if (choosing)
            {
                game.session.armies.front().roster.currentCompany = companySlot;
            }

            openDialog(&game, companySlot, choosing, true);
            return;
        }
    }

    constexpr int lastCompany = 132;
    notice(&game, lastCompany);
}

int transfer_list::companyCost(const Company & company)
{
    constexpr int rankCost = 50;
    int companyCost = rankCost * company.companyCommander->rank;

    for (const auto * card : company.cards)
    {
        if (card != nullptr)
        {
            companyCost += card->cost;
        }
    }

    return companyCost;
}

void openTransferScreen(Game * game, int detachmentSlot)
{
    Session * session = &game->session;
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Company * company = &quickBattleSetup->companies.at(quickBattleSetup->companySlot);

    if ((session->flags & session_flag::opening) != 0)
    {
        notice(game, transfer_screen_layout::removeMessage);
        return;
    }

    const bool choosing = company->cards.at(detachmentSlot) == nullptr;

    if (!session->strategicMap)
    {
        if (choosing)
        {
            company->current = detachmentSlot;
        }
        else if (message(quickBattleSetup->strings,
                         transfer_screen_layout::confirmRemoval,
                         quickBattleSetup->prompt.data(),
                         sizeof quickBattleSetup->prompt) &&
                 layoutPrompt(game, quickBattleSetup->prompt.data()))
        {
            quickBattleSetup->companyScreen.transferScreen.transferSlot = detachmentSlot;
            game->focus = 0;
            game->screen = Screen::RemoveCard;
        }

        return;
    }

    if (choosing)
    {
        company->current = session->armies.front().roster.currentDetachmentSlot.at(quickBattleSetup->companySlot) =
            detachmentSlot;

        if (session->transferDetachments.count == 0U)
        {
            return;
        }
    }
    else if (session->armies.front().cards.at(1) == nullptr)
    {
        notice(game, transfer_screen_layout::lockedMessage);
        return;
    }

    openDialog(game, detachmentSlot, choosing, false);
}

/* Moving into the list costs nothing and stamps the home region. Removing permanently
   refunds half cost. Preserve sparse detachment slots while closing the gap in the compact tactical
   order. */
namespace
{

bool removeCard(Game * game, int detachmentSlot, bool transferScreen)
{
    Session * session = &game->session;
    RegimentRoster * army = &session->armies.front().roster;
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Company * company = &quickBattleSetup->companies.at(quickBattleSetup->companySlot);
    int i = 0;

    while ((i < board::detachmentSlots) && (session->armies.front().cards.at(i) != nullptr) &&
           (std::cmp_not_equal(session->armies.front().company.at(i), quickBattleSetup->companySlot) ||
            (session->armies.front().detachmentSlots.at(i) != detachmentSlot + 1)))
    {
        i++;
    }

    if ((i == board::detachmentSlots) || (session->armies.front().cards.at(i) == nullptr) ||
        (session->armies.front().cards.at(1) == nullptr))
    {
        return false;
    }

    const DetachmentCard * card = session->armies.front().cards.at(i);

    if (transferScreen)
    {
        DetachmentList * list = &session->transferDetachments;

        if (list->count >= list->records.size())
        {
            return false;
        }

        auto & item = list->records.at(list->count++);
        item.at(0) = army->experience.at(i);
        item.at(1) = army->serial.at(i);
        memcpy(&item.at(transfer_record::name), army->detachmentCommanders.at(i).data(), record_size::titleBytes);
        item.at(transfer_record::strength) = army->strength.at(i);
        item.at(transfer_record::high) = static_cast<uint8_t>(army->live.at(i) >> binary::wordBits);
        item.at(transfer_record::middle) = static_cast<uint8_t>(army->live.at(i) >> binary::byteBits);
        item.at(transfer_record::low) = static_cast<uint8_t>(army->live.at(i));
        item.at(transfer_record::keyLow) = static_cast<uint8_t>(card->key);
        item.at(transfer_record::keyHigh) = static_cast<uint8_t>(static_cast<uint16_t>(card->key) >> binary::byteBits);
        item.at(transfer_record::status) = army->status.at(i);
        item.at(transfer_record::hasMissingUnits) = army->hasMissingUnits.at(i);
        item.at(transfer_record::region) = army->region;
    }
    else
    {
        const int refund = card->cost / 2;

        if ((refund < 0) || (game->setup.resourcePoints.front() > INT_MAX - refund))
        {
            return false;
        }

        game->setup.resourcePoints.front() += refund;
        army->resourcePoints = game->setup.resourcePoints.front();
    }

    company->cards.at(detachmentSlot) = nullptr;
    company->current = army->currentDetachmentSlot.at(quickBattleSetup->companySlot) = detachmentSlot;

    while ((i < transfer_screen_layout::lastDetachmentSlot) && (session->armies.front().cards.at(i + 1) != nullptr))
    {
        moveCard(session, i, i + 1);
        i++;
    }

    session->armies.front().cards.at(i) = nullptr;
    return true;
}

bool allowed(const Session * session, const TransferRecord & item)
{
    return (item.at(transfer_record::region) == UINT8_MAX) ||
           (item.at(transfer_record::region) == session->armies.front().roster.region);
}

/* A region mismatch leaves the chooser open. Use the receiving company's next serial
   without consuming a name or a random draw. */
int assignCard(Game * game, int detachmentSlot, unsigned index)
{
    Session * session = &game->session;
    DetachmentList * list = &session->transferDetachments;
    auto * quickBattleSetup = game->quickBattleSetup.get();
    Company * company = &quickBattleSetup->companies.at(quickBattleSetup->companySlot);

    if ((index >= list->count) || (company->cards.at(detachmentSlot) != nullptr) ||
        (session->armies.front().cards.at(transfer_screen_layout::lastDetachmentSlot) != nullptr) ||
        (company->assigned >= transfer_screen_layout::serialLimit))
    {
        return transfer_screen_layout::noSpace;
    }

    const auto & item = list->records.at(index);

    if (!allowed(session, item))
    {
        return transfer_screen_layout::locked;
    }

    const DetachmentCard * card = findDetachmentCard(&game->catalogue, detachmentCardKey(item));

    if ((card == nullptr) || ((card->nationality & company->companyCommander->nationality.at(detachmentSlot)) == 0U))
    {
        return transfer_screen_layout::incompatibleNationality;
    }

    if ((card->class_mask & company->companyCommander->category.at(detachmentSlot)) == 0U)
    {
        return transfer_screen_layout::wrongClass;
    }

    company->cards.at(detachmentSlot) = card;
    company->serial.at(detachmentSlot) = ++company->assigned;
    memcpy(company->detachmentCommanders.at(detachmentSlot).data(), &item.at(transfer_record::name), record_size::titleBytes);
    company->detachmentCommanders.at(detachmentSlot).back() = 0;
    const int i = insertCard(game, company, detachmentSlot);

    if (i < 0)
    {
        company->cards.at(detachmentSlot) = nullptr;
        company->assigned--;
        return transfer_screen_layout::noSpace;
    }

    RegimentRoster * army = &session->armies.front().roster;
    army->experience.at(i) = item.at(0);
    army->strength.at(i) = item.at(transfer_record::strength);
    army->hasMissingUnits.at(i) =
        std::cmp_less(item.at(transfer_record::strength), card->count) ? 1 : item.at(transfer_record::hasMissingUnits);
    army->live.at(i) = (uint32_t{item.at(transfer_record::high)} << binary::wordBits) |
                       (uint32_t{item.at(transfer_record::middle)} << binary::byteBits) | item.at(transfer_record::low);
    army->status.at(i) = item.at(transfer_record::status);
    army->tail.at(i) = item.at(transfer_record::region);
    const auto tail = std::span{list->records}.first(list->count).subspan(index);
    std::ranges::move(tail.subspan(1), tail.begin());
    list->count--;
    return 0;
}

void selectItem(TransferScreen * transferScreen, int index, int total)
{
    if ((index < 0) || (index >= total))
    {
        return;
    }

    const int rows = transferScreen->controls.front().rect.h / transfer_screen_id::row;
    transferScreen->index = index;

    transferScreen->first = std::min(index, transferScreen->first);

    if (index >= transferScreen->first + rows)
    {
        transferScreen->first = index - rows + 1;
    }
}

} // namespace

namespace
{

void transferKey(Input input, TransferScreen * transferScreen, int & command, int total)
{
    if ((input.key == key_code::escape) || (input.key == 'c'))
    {
        command = quick_battle_ui::cancel;
    }

    if (input.key == key_code::enter)
    {
        command = transferScreen->focus;
    }

    if (transferScreen->choosing)
    {
        if ((input.key == key_code::keyDown) || (input.key == key_code::keyUp))
        {
            selectItem(transferScreen, transferScreen->index + (input.key == key_code::keyUp ? -1 : 1), total);
        }

        if ((input.key == key_code::keyHome) || (input.key == key_code::keyEnd))
        {
            selectItem(transferScreen, input.key == key_code::keyHome ? 0 : total - 1, total);
        }
    }
    else if ((input.key == 'r') || (input.key == 't'))
    {
        command = input.key == 'r' ? transfer_screen_id::remove : transfer_screen_id::transferButton;
    }
}

void transferCursor(Game * game, Input input, TransferScreen * transferScreen, int & command, int total)
{
    int hit = 0;

    for (int i = 0; i < transferScreen->count; i++)
    {
        const OptionControl * control = &transferScreen->controls.at(i);
        const Rect rect = control->rect;

        if ((control->type == 2) || (input.x < rect.x) || (input.x >= rect.x + rect.w) || (input.y < rect.y) ||
            (input.y >= rect.y + rect.h))
        {
            continue;
        }

        hit = transferScreen->focus = control->id;

        if ((hit == transfer_screen_id::listControl) && (input.type == EventType::Down))
        {
            if (input.x >= rect.x + rect.w - transfer_screen_layout::scrollWidth)
            {
                scroll_bar::press(
                    *game,
                    scroll_bar::listBar(rect),
                    transferScreen->index,
                    total,
                    rect.h / transfer_screen_id::row,
                    [](Game & owner, int row)
                    { selectItem(&owner.quickBattleSetup->companyScreen.transferScreen, row, owner.scrollHold.count); });
            }
            else
            {
                selectItem(transferScreen, transferScreen->first + ((input.y - rect.y) / transfer_screen_id::row), total);
            }
        }
    }

    if (input.type == EventType::Down)
    {
        game->pressed = hit;
    }

    if (input.type == EventType::Up)
    {
        if ((hit != transfer_screen_id::listControl) && (hit == game->pressed))
        {
            command = hit;
        }

        game->pressed = 0;
    }
}

void removeCompany(Game & game, int companySlot, bool store)
{
    auto & session = game.session;
    auto & army = session.armies.front().roster;
    auto & quickBattleSetup = *game.quickBattleSetup;
    auto & company = quickBattleSetup.companies.at(companySlot);

    if (store && !transfer_list::storeCompany(session, companySlot))
    {
        return;
    }

    const int companyCost = transfer_list::companyCost(company);
    int destination = 0;

    for (int i = 0; (i < board::detachmentSlots) && (session.armies.front().cards.at(i) != nullptr); i++)
    {
        if (std::cmp_not_equal(session.armies.front().company.at(i), companySlot))
        {
            if (destination != i)
            {
                moveCard(&session, destination, i);
            }

            destination++;
        }
    }

    std::ranges::fill(std::span{session.armies.front().cards}.subspan(destination), nullptr);
    company = {};
    army.mask &= ~binary::bit(companySlot);
    session.armies.front().companies--;
    quickBattleSetup.companySlot = army.currentCompany = companySlot;
    army.companyCommander.at(companySlot) = {};
    army.nextSerial.at(companySlot) = 0;
    army.currentDetachmentSlot.at(companySlot) = 0;
    auto & campaignRegiment = session.campaignRegiments.at(session.campaignRegimentIndex);
    campaignRegiment.originals.at(companySlot) = {};
    campaignRegiment.labels.at(companySlot) = session.view.casualtyScreen.labels.at(companySlot) = {};

    if (!store)
    {
        game.setup.resourcePoints.front() += companyCost / 2;
        army.resourcePoints = game.setup.resourcePoints.front();
    }
}

bool eligible(const Session & session, const CompanyRecord & record)
{
    const auto home = record.bytes.at(record.header + regiment_record::companyBytes - 1);
    return (home == UINT8_MAX) || (home == session.armies.front().roster.region);
}

void assignCompany(Game & game, int companySlot, int index)
{
    auto & session = game.session;
    auto & army = session.armies.front().roster;
    auto & quickBattleSetup = *game.quickBattleSetup;
    auto & records = session.transferList.records;
    auto & record = records.at(index);
    auto & company = quickBattleSetup.companies.at(companySlot);

    if (!eligible(session, record))
    {
        constexpr int wrongRegion = 129;
        notice(&game, wrongRegion);
        return;
    }

    Reader reader{.p = record.bytes.data(), .left = record.bytes.size()};
    Regiment source{};

    if ((company.companyCommander != nullptr) ||
        !readRegionalCompany(&reader, &source, companySlot, record.bytes.data(), &game.catalogue) || (reader.left != 0) ||
        (source.cursor.at(companySlot) >= 4) || (source.nextSerial.at(companySlot) == 0))
    {
        return;
    }

    int start = 0;
    int count = 0;

    while ((count < board::detachmentSlots) && (session.armies.front().cards.at(count) != nullptr))
    {
        if (std::cmp_less(session.armies.front().company.at(count), companySlot))
        {
            start++;
        }

        count++;
    }

    if (count + source.detachmentCount > board::detachmentSlots)
    {
        return;
    }

    for (int i = count - 1; (source.detachmentCount != 0) && (i >= start); i--)
    {
        moveCard(&session, i + source.detachmentCount, i);
    }

    army.companyCommander.at(companySlot) = source.companyCommanders.at(companySlot);
    army.nextSerial.at(companySlot) = source.nextSerial.at(companySlot);
    army.currentDetachmentSlot.at(companySlot) = source.cursor.at(companySlot);
    transfer_list::importCompanyCommander(quickBattleSetup, army, companySlot);
    company.current = source.cursor.at(companySlot);

    for (int i = 0; i < source.detachmentCount; i++)
    {
        const int destination = start + i;
        const int card = source.detachmentSlots.at(i) - 1;
        session.armies.front().cards.at(destination) = findDetachmentCard(&game.catalogue, source.keys.at(i));
        session.armies.front().company.at(destination) = companySlot;
        session.armies.front().detachmentSlots.at(destination) = card + 1;
        company.cards.at(card) = session.armies.front().cards.at(destination);
        company.detachmentCommanders.at(card) = army.detachmentCommanders.at(destination) = source.detachmentCommanders.at(i);
        company.serial.at(card) = army.serial.at(destination) = source.serial.at(i);
        army.strength.at(destination) = source.strength.at(i);
        army.experience.at(destination) = source.experience.at(i);
        army.live.at(destination) = source.live.at(i);
        army.tail.at(destination) = source.tail.at(i);
        army.status.at(destination) = record.bytes.at(source.detachmentRecordOffset.at(i) + transfer_record::status);
        army.hasMissingUnits.at(destination) =
            record.bytes.at(source.detachmentRecordOffset.at(i) + transfer_record::hasMissingUnits);
    }

    army.mask |= binary::bit(companySlot);
    quickBattleSetup.companySlot = army.currentCompany = companySlot;
    session.armies.front().companies++;
    auto & campaignRegiment = session.campaignRegiments.at(session.campaignRegimentIndex);
    // insert_company renumbers the first label. The second label and
    // opaque company commander bytes travel with the company.
    auto & labels = source.labels.at(companySlot);
    text::write(labels.front(), "%d", companySlot + 1);
    const auto oldLength = record.bytes.front();
    record.bytes.erase(record.bytes.begin() + 1, record.bytes.begin() + 1 + oldLength);
    record.bytes.insert(record.bytes.begin() + 1, static_cast<uint8_t>('1' + companySlot));
    record.bytes.front() = 1;
    record.header = record.header + 1 - oldLength;
    session.view.casualtyScreen.labels.at(companySlot) = campaignRegiment.labels.at(companySlot) =
        source.labels.at(companySlot);
    record.bytes.resize(record.header + regiment_record::companyBytes);
    campaignRegiment.originals.at(companySlot) = std::move(record);
    records.erase(records.begin() + index);
}

void transferCompany(Game * game, const TransferScreen & transferScreen, int command)
{
    if (transferScreen.choosing && ((command == quick_battle_ui::done) || (command == transfer_screen_id::listControl)))
    {
        assignCompany(*game, transferScreen.transferSlot, transferScreen.index);
    }
    else if (!transferScreen.choosing &&
             ((command == transfer_screen_id::remove) || (command == transfer_screen_id::transferButton)))
    {
        removeCompany(*game, transferScreen.transferSlot, command == transfer_screen_id::transferButton);
    }
    else
    {
        return;
    }

    if (game->screen != Screen::EmptyArmy)
    {
        closeTransferScreen(game);
    }
}

void transferCommand(Game * game, const TransferScreen * transferScreen, int command)
{
    if (command == quick_battle_ui::cancel)
    {
        closeTransferScreen(game);
    }
    else if (transferScreen->wholeCompany)
    {
        transferCompany(game, *transferScreen, command);
    }
    else if (transferScreen->choosing && ((command == quick_battle_ui::done) || (command == transfer_screen_id::listControl)))
    {
        const int error = assignCard(game, transferScreen->transferSlot, transferScreen->index);

        if (error != transfer_screen_layout::locked)
        {
            closeTransferScreen(game);
            refreshCompanyScreen(game);
        }

        if (error != 0)
        {
            notice(game, error);
        }
    }
    else if (!transferScreen->choosing &&
             ((command == transfer_screen_id::remove) || (command == transfer_screen_id::transferButton)))
    {
        const bool ok = removeCard(game, transferScreen->transferSlot, command == transfer_screen_id::transferButton);
        closeTransferScreen(game);

        if (ok)
        {
            refreshCompanyScreen(game);
        }

        if (!ok)
        {
            notice(game, transfer_screen_layout::noSpace);
        }
    }
}

} // namespace

void transferScreenInput(Game * game, Input input)
{
    TransferScreen * transferScreen = &game->quickBattleSetup->companyScreen.transferScreen;
    int command = 0;
    const int total = transferScreen->wholeCompany ? static_cast<int>(game->session.transferList.records.size())
                                                   : static_cast<int>(game->session.transferDetachments.count);

    if ((input.type == EventType::Move) || (input.type == EventType::Down) || (input.type == EventType::Up))
    {
        game->x = input.x;
        game->y = input.y;
    }

    if (game->screen == Screen::EmptyArmy)
    {
        const int hit = buttonAt(game->answers.data(), 1, game->x, game->y);

        if (input.type == EventType::Down)
        {
            game->pressed = hit;
        }

        if (((input.type == EventType::Key) && ((input.key == key_code::enter) || (input.key == key_code::escape))) ||
            ((input.type == EventType::Up) && (hit != 0) && (game->pressed == hit)))
        {
            game->screen = Screen::TransferCard;
        }

        if (input.type == EventType::Up)
        {
            game->pressed = 0;
        }

        return;
    }

    if (input.type == EventType::Key)
    {
        transferKey(input, transferScreen, command, total);
    }
    else
    {
        transferCursor(game, input, transferScreen, command, total);
    }

    transferCommand(game, transferScreen, command);
}

namespace
{

void drawCompanyPreview(Game * game, const CompanyRecord & record)
{
    constexpr Rect box{.x = 385, .y = 125, .w = 141, .h = 141};
    constexpr int ink = 0x5248;
    constexpr int background = 0x1800;
    fill(&game->surface, box, background);
    bevel(&game->surface, box, 0, true);
    Reader reader{.p = record.bytes.data(), .left = record.bytes.size()};
    Regiment company{};

    if (!readRegionalCompany(&reader, &company, 0, reader.p, &game->catalogue))
    {
        return;
    }

    const auto categories = std::span{company.companyCommanders.front()}.last(4 * sizeof(uint32_t));
    Reader badges{.p = categories.data(), .left = categories.size()};
    int next = 0;

    for (int detachmentSlot = 0; detachmentSlot < 4; detachmentSlot++)
    {
        const int x = 400 + (transfer_screen_layout::previewPitch * (detachmentSlot / 2));
        const int y = 168 + (transfer_screen_layout::previewRow * (detachmentSlot % 2));
        const unsigned mask = dword(&badges);

        if ((next < company.detachmentCount) && (company.detachmentSlots.at(next) == detachmentSlot + 1))
        {
            const auto * card = findDetachmentCard(&game->catalogue, company.keys.at(next));
            const int index = card->count == 0 ? 0 : art::iconIndex(card->unitTypes.front()->icon);
            icon(game, game->unit_icons.asImage(), index, x, y);
            std::array<char, record_size::titleBytes> count{};
            text::write(count, "%d", company.strength.at(next++));
            paintText(&game->surface, game->font.asFile(), count.data(), x + transfer_screen_layout::strengthX, y + 4, ink);
        }
        else
        {
            unsigned badge = 0;

            while ((badge < transfer_screen_layout::badgeCount) && (mask != (transfer_screen_layout::firstBadge << badge)))
            {
                badge++;
            }

            if (badge < transfer_screen_layout::badgeCount)
            {
                icon(game, game->quickBattleSetup->badges.asImage(), badge, x, y);
            }
            else
            {
                constexpr int size = transfer_screen_layout::badgeSize;
                fill(&game->surface, Rect{.x = x, .y = y, .w = size, .h = size}, quick_battle_ui::paper);
            }

            paintText(&game->surface, game->font.asFile(), "-", x + transfer_screen_layout::emptyX, y + 4, ink);
        }
    }
}

void drawChoices(Game * game, const TransferScreen * t)
{
    const DetachmentList * list = &game->session.transferDetachments;
    const auto & companies = game->session.transferList.records;
    const int total = t->wholeCompany ? static_cast<int>(companies.size()) : static_cast<int>(list->count);
    Surface * out = &game->surface;
    const Rect rect = t->controls.front().rect;
    const bool focus = (t->focus == transfer_screen_id::listControl) && (game->screen == Screen::TransferCard);
    fill(out, rect, quick_battle_ui::paper);
    bevel(out, rect, 1, focus);

    for (int i = t->first; (i < total) && (i < t->first + (rect.h / transfer_screen_id::row)); i++)
    {
        const bool selected = i == t->index;
        const int availableInk = selected ? quick_battle_ui::highlight : quick_battle_ui::dim;
        const bool available =
            t->wholeCompany ? eligible(game->session, companies.at(i)) : allowed(&game->session, list->records.at(i));
        const int ink = available ? availableInk : 0x1ce7;
        const int y = rect.y + ((i - t->first) * transfer_screen_id::row);
        fill(out,
             Rect{.x = rect.x, .y = y, .w = rect.w - transfer_screen_layout::scrollWidth, .h = transfer_screen_id::row},
             selected ? transfer_screen_layout::activeRow : quick_battle_ui::paper);
        fill(out, Rect{.x = rect.x, .y = y, .w = rect.w - transfer_screen_layout::scrollWidth, .h = 1}, ink);
        fill(out,
             Rect{.x = rect.x, .y = y + transfer_screen_id::row - 1, .w = rect.w - transfer_screen_layout::scrollWidth, .h = 1},
             ink);
        std::array<char, record_size::rosterNameBytes> name = {};
        const auto * label = t->wholeCompany ? &companies.at(i).bytes.at(companies.at(i).header)
                                             : &list->records.at(i).at(transfer_record::name);
        memcpy(name.data(), label, record_size::titleBytes);
        paintText(out,
                  game->font.asFile(),
                  name.data(),
                  rect.x + transfer_screen_layout::textLeft,
                  y + transfer_screen_layout::textTop,
                  ink);
        icon(game, game->card_icons.asImage(), 0, rect.x, y + 2);
    }

    const Rect bar = scroll_bar::listBar(rect);
    bevel(out, bar, 1, focus);
    scroll_bar::draw(*game, game->setup.scroll, bar, t->index, total, focus);

    if (t->wholeCompany)
    {
        drawCompanyPreview(game, companies.at(t->index));
        return;
    }

    const auto & item = list->records.at(t->index);
    const DetachmentCard * card = findDetachmentCard(&game->catalogue, detachmentCardKey(item));

    if ((card == nullptr) || (card->count == 0))
    {
        return;
    }

    const int x = t->bounds.x + 264;
    const int y = t->bounds.y + ((t->bounds.h - 200) / 2);
    blit(out, &game->quickBattleSetup->companyScreen.box, 0, x, y, false);
    /* The transfer window clears its own 156x78 preview rectangle
       before the preview timer starts. It is centred on the dialog's
       unit origin, independently of the frame artwork. */
    fill(out,
         Rect{
             .x = x + transfer_screen_layout::imageLeft,
             .y = y + transfer_screen_layout::imageTop,
             .w = transfer_screen_layout::imageWidth,
             .h = transfer_screen_layout::imageHeight,
         },
         0);
    const File font = game->setup.small_font.asFile();
    std::array<char, transfer_screen_layout::captionBytes> text{};
    text::write(text, "Detachment %d", static_cast<int8_t>(item.at(1)));
    centre(game, font, text.data(), x + transfer_screen_layout::centre, y + 3, transfer_screen_layout::captionColour);
    centre(
        game, font, card->name.data(), x + transfer_screen_layout::centre, y + transfer_screen_layout::nameTop, palette::white);
    centre(game,
           font,
           card->category.data(),
           x + transfer_screen_layout::centre,
           y + transfer_screen_layout::categoryTop,
           palette::white);
    memcpy(text.data(), &item.at(transfer_record::name), record_size::titleBytes);
    text.at(record_size::titleBytes) = 0;
    centre(game,
           font,
           text.data(),
           x + transfer_screen_layout::centre,
           y + transfer_screen_layout::descriptionTop,
           palette::white);

    for (int i = 0; i < 2; i++)
    {
        icon(game,
             game->card_icons.asImage(),
             card->icons.at(i) / transfer_screen_layout::iconBytes,
             x + transfer_screen_layout::iconsLeft + (transfer_screen_layout::iconPitch * i),
             y + transfer_screen_layout::iconsTop);
    }

    icon(game,
         game->unit_icons.asImage(),
         card->unitTypes.front()->icon / transfer_screen_layout::iconBytes,
         x + transfer_screen_layout::lastIcon,
         y + transfer_screen_layout::iconsTop);
    const bool detachmentHasMissingUnits = std::cmp_less(item.at(transfer_record::strength), card->count);

    if (detachmentHasMissingUnits)
    {
        text::write(text, "%u of %d", item.at(transfer_record::strength), card->count);
    }
    else
    {
        text::write(text, "%d", card->count);
    }

    centre(game,
           font,
           text.data(),
           x + (detachmentHasMissingUnits ? transfer_screen_layout::shortCountLeft : transfer_screen_layout::countLeft),
           y + transfer_screen_layout::iconsTop,
           palette::white);
}

} // namespace

void drawTransferScreen(Game * game)
{
    const TransferScreen * transferScreen = &game->quickBattleSetup->companyScreen.transferScreen;
    drawPanel(game, transferScreen->bounds);

    if (transferScreen->choosing)
    {
        drawChoices(game, transferScreen);
    }

    for (int i = 0; i < transferScreen->count; i++)
    {
        const OptionControl * control = &transferScreen->controls.at(i);
        const Rect rect = control->rect;

        if (control->type == 2)
        {
            const auto font = transferScreen->wholeCompany && transferScreen->choosing ? game->setup.small_font.asFile()
                                                                                       : game->font.asFile();
            centre(game,
                   font,
                   control->label.front().data(),
                   rect.x + (rect.w / 2),
                   rect.y + ((rect.h - art::fontHeight(font)) / 2),
                   palette::white);
        }

        if (control->type == transfer_screen_layout::buttonType)
        {
            const int frame = game->pressed == control->id ? 2 : static_cast<int>(transferScreen->focus == control->id);
            blit(&game->surface, &control->art, frame, rect.x, rect.y, true);
        }
    }
}
