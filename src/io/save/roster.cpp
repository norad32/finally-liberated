#include "io/save/roster.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/region.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/roster_file.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/load_log.hpp"
#include "io/save/roster_company.hpp"
#include "io/save/roster_detachment.hpp"
#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace save_io
{

namespace
{

std::optional<roster_file::RegimentRecord> captureImportedHeader(const CampaignRegiment & campaignRegiment)
{
    // Retain the original name, padding and grid when the regiment moves.
    Reader reader = readerOf(campaignRegiment.source);
    auto record = decode<roster_file::RegimentRecord>(reader);

    if (!record)
    {
        return std::nullopt;
    }

    record->currentCompany = campaignRegiment.roster.currentCompany;
    record->companies = campaignRegiment.companies;
    record->companyMask = campaignRegiment.roster.mask;
    record->region = campaignRegiment.roster.region;
    record->actions = campaignRegiment.actions;
    return record;
}

std::optional<SavedRegiment> captureRoster(const Session & session, RosterSource source)
{
    const auto * campaignRegiment = source.campaignRegiment;
    const auto & roster = source.roster.get();
    const auto & armySource = session.armies.at(source.armyIndex).source;
    const auto & packed = campaignRegiment != nullptr ? campaignRegiment->source : armySource;

    if (!packed.empty())
    {
        if (campaignRegiment == nullptr)
        {
            Reader reader = readerOf(packed);
            return decode<SavedRegiment>(reader);
        }

        const auto header = captureImportedHeader(*campaignRegiment);
        auto companies = captureRosterCompanies(session, source, roster.mask);

        if (!header || !companies)
        {
            return std::nullopt;
        }

        return SavedRegiment{.regiment = *header, .companies = std::move(*companies)};
    }

    const bool preset = source.kind(session) == RosterKind::Preset;
    const int count = campaignRegiment != nullptr ? campaignRegiment->companies : session.armies.at(source.armyIndex).companies;
    const unsigned present = preset ? 1 : roster.mask;
    const auto & name = campaignRegiment != nullptr ? campaignRegiment->name : session.regiment;
    roster_file::RegimentRecord record;
    std::copy_n(name.begin(), record.name.size(), record.name.begin());
    record.currentCompany = preset ? 0 : roster.currentCompany;
    record.companies = preset ? 1 : count;
    record.unknown2.front() = 1;
    record.companyMask = present;
    record.region = preset ? session.enemyRegion : roster.region;
    record.actions = campaignRegiment != nullptr ? campaignRegiment->actions : 1;

    // Fresh rosters have an empty strategic grid, even after tactical deployment.
    for (auto & strip : record.places)
    {
        strip.fill({.y = -2});
    }

    auto companies = captureRosterCompanies(session, source, present);

    if (!companies)
    {
        return std::nullopt;
    }

    return SavedRegiment{.regiment = record, .companies = std::move(*companies)};
}

bool hasKnownDetachments(LoadLog & log, const SavedRegiment & saved, const Catalogue & catalogue)
{
    for (const auto & company : saved.companies)
    {
        for (const auto & detachment : company.detachments)
        {
            if (findDetachmentCard(&catalogue, detachment.card) == nullptr)
            {
                return log.reject(LoadFailure::ContentMissing, "unknown detachment {}", detachment.card);
            }
        }
    }

    return true;
}

bool restoreHuman(LoadLog & log, SavedRegiment saved, Session & session, const Catalogue & catalogue, int armyIndex)
{
    if (!hasKnownDetachments(log, saved, catalogue))
    {
        return false;
    }

    const uint8_t present = saved.regiment.companyMask;

    // 0.1.0 stored an empty company slot if the player cancelled the list of company commanders.
    if ((saved.regiment.currentCompany >= 4) || ((present & binary::bit(saved.regiment.currentCompany)) == 0U))
    {
        saved.regiment.currentCompany = static_cast<uint8_t>(std::countr_zero(present));
    }

    const auto bytes = encode(saved);
    Reader reader = readerOf(bytes);
    Regiment army{};

    if (!readRegiment(&reader, &army, &catalogue) || (army.detachmentCount == 0))
    {
        return log.reject(LoadFailure::Damaged, "its regiment has no detachments or damaged ones");
    }

    // Keep the entire original roster for exact Quick Battle resaves.
    session.armies.at(armyIndex).source = bytes;
    session.armies.at(armyIndex).companies = army.companies;
    auto & roster = session.armies.at(armyIndex).roster;
    roster.mask = present;

    if (armyIndex == session.viewer)
    {
        session.view.casualtyScreen.labels = army.labels;
    }

    for (size_t i = 0; i < roster.companyCommander.size(); i++)
    {
        std::copy_n(army.companyCommanders.at(i).begin(), record_size::titleBytes, roster.companyCommander.at(i).begin());
    }

    return restoreQuickBattleDetachments(log, session, catalogue, army, armyIndex);
}

} // namespace

std::optional<std::vector<SavedRegiment>> captureCampaignRosters(const Session & session)
{
    std::vector<SavedRegiment> regiments;

    for (int i = 0; i < std::max(session.campaignRegimentCount, 1); i++)
    {
        const auto & campaignRegiment = session.campaignRegiments.at(i);
        const RosterSource source = session.campaignRegimentCount == 0 ? RosterSource{.roster = session.armies.front().roster}
                                                                       : RosterSource{
                                                                             .roster = campaignRegiment.roster,
                                                                             .campaignRegiment = &campaignRegiment,
                                                                         };
        auto regiment = captureRoster(session, source);

        if (!regiment)
        {
            return std::nullopt;
        }

        regiments.push_back(std::move(*regiment));
    }

    return regiments;
}

bool captureQuickBattleRosters(const Session & session, QuickBattleRosters & players)
{
    for (int armyIndex = 0; armyIndex < session.armyCount; armyIndex++)
    {
        if (isHuman(session, armyIndex))
        {
            auto & player = players.at(armyIndex);
            player = captureRoster(session, {.roster = session.armies.at(armyIndex).roster, .armyIndex = armyIndex});

            if (!player)
            {
                return false;
            }
        }
    }

    return true;
}

bool restoreQuickBattleRosters(LoadLog & log,
                               const QuickBattleRosters & players,
                               Session & session,
                               const Catalogue & catalogue)
{
    const auto isPresent = [](const auto & player) { return player.has_value(); };
    const auto * const first = std::ranges::find_if(players, isPresent);

    if (first == players.end())
    {
        return log.reject(LoadFailure::Damaged, "no army is played by a human");
    }

    session.viewer = static_cast<int>(std::distance(players.begin(), first));

    for (size_t armyIndex = 0; armyIndex < players.size(); armyIndex++)
    {
        const auto & player = players.at(armyIndex);
        const Place place{log, "army", static_cast<int>(armyIndex) + 1};
        session.armies.at(armyIndex).human = player.has_value();

        if (player && !restoreHuman(log, *player, session, catalogue, static_cast<int>(armyIndex)))
        {
            return false;
        }
    }

    return true;
}

} // namespace save_io
