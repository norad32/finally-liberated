#include "io/save/battle_player.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/deployment_edge.hpp"
#include "fl/battle/limits.hpp"
#include "fl/game.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/battle_detachment.hpp"
#include "io/save/company_header.hpp"
#include "io/save/load_log.hpp"
#include "io/save/player_header.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace save_io
{

namespace
{

struct DeploymentTotals
{
    std::array<int, map_limits::detachmentSlots> indices{};
    int deployed{};
    int detachment{};
    int moraleScore{};
};

std::optional<SavedCompany> captureCompany(const Session & session, int armyIndex, int company)
{
    const auto & cards = session.armies.at(armyIndex).cards;
    std::array<int, map_limits::detachmentSlots> indices{};
    size_t count = 0;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if ((cards.at(i) != nullptr) && std::cmp_equal(session.armies.at(armyIndex).company.at(i), company))
        {
            indices.at(count++) = i;
        }
    }

    const auto detachments = std::span{indices}.first(count);
    SavedCompany saved{.company = captureCompanyHeader(session, armyIndex, company, detachments)};

    for (const int index : detachments)
    {
        auto detachment = captureDetachment(session, armyIndex, index, *cards.at(index));

        if (!detachment)
        {
            return std::nullopt;
        }

        saved.detachments.push_back(std::move(*detachment));
    }

    return saved;
}

std::optional<SavedPlayer> capturePlayer(const Session & session, int armyIndex)
{
    const bool quickBattle = (session.flags & session_flag::quickBattle) != 0;
    const bool editable =
        (quickBattle && isHuman(session, armyIndex)) || ((session.campaignRegimentCount != 0) && (armyIndex == session.viewer));
    SavedPlayer saved{.player = capturePlayerHeader(session, armyIndex, armyEdge(session, armyIndex))};

    // Loading compacts the tactical companies, not the original roster.
    for (int i = 0; i < 4; i++)
    {
        if (editable && !session.restored)
        {
            if ((session.armies.at(armyIndex).roster.mask & binary::bit(i)) == 0U)
            {
                continue;
            }
        }
        else if (i >= session.armies.at(armyIndex).companies)
        {
            break;
        }

        auto company = captureCompany(session, armyIndex, i);

        if (!company)
        {
            return std::nullopt;
        }

        saved.companies.push_back(std::move(*company));
    }

    return saved;
}

bool restoreCompany(LoadLog & log,
                    const SavedCompany & saved,
                    Game & game,
                    int armyIndex,
                    bool computerControlled,
                    unsigned company,
                    unsigned compact,
                    DeploymentTotals & totals)
{
    Session & session = game.session;
    const auto header = [&]
    {
        const Place place{log, "company", static_cast<int>(compact) + 1};
        return restoreCompanyHeader(log, saved.company, session, company, compact);
    }();

    if (!header)
    {
        return false;
    }

    const unsigned count = header->detachmentCount;

    if (count != saved.detachments.size())
    {
        return false;
    }

    for (unsigned j = 0; j < count; j++, totals.detachment++)
    {
        const int index = totals.detachment;
        const Place place{log, "detachment", index + 1};
        auto & assigned = session.armies.at(armyIndex).company.at(index);

        if (!computerControlled && !log.expect("company", int64_t{assigned} + 1, int64_t{company} + 1))
        {
            return false;
        }

        assigned = compact;

        if ((totals.deployed != 0) && (index >= totals.deployed))
        {
            return log.reject(LoadFailure::Damaged, "only {} detachments can be deployed", totals.deployed);
        }

        const DetachmentSlot detachmentSlot{
            .armyIndex = armyIndex,
            .index = index,
            .rosterIndex = totals.deployed != 0 ? totals.indices.at(index) : index,
        };
        const bool complete =
            restoreDetachment(log, saved.detachments.at(j), session, game.catalogue, game.random, detachmentSlot);

        if (!complete)
        {
            return log.reject(LoadFailure::Damaged, "its values don't fit");
        }

        totals.moraleScore += session.armies.at(armyIndex).baseline.at(index);
    }

    return true;
}

bool restoreCompanies(LoadLog & log,
                      const SavedPlayer & saved,
                      Game & game,
                      int armyIndex,
                      const PlayerHeader & header,
                      DeploymentTotals & totals)
{
    const Session & session = game.session;
    const bool sparse = (header.quickBattle && isHuman(session, armyIndex)) ||
                        ((session.campaignRegimentCount != 0) && !header.computerControlled);
    unsigned compact = 0;

    for (unsigned i = 0; i < 4; i++)
    {
        if (sparse)
        {
            if ((session.armies.at(armyIndex).roster.mask & binary::bit(i)) == 0U)
            {
                continue;
            }
        }
        else if (i >= header.companies)
        {
            break;
        }

        if ((compact >= saved.companies.size()) ||
            !restoreCompany(log, saved.companies.at(compact), game, armyIndex, header.computerControlled, i, compact, totals))
        {
            return false;
        }

        compact++;
    }

    return log.expect("companies", static_cast<int64_t>(saved.companies.size()), compact);
}

bool validDeployment(LoadLog & log,
                     const Session & session,
                     int armyIndex,
                     const PlayerHeader & header,
                     const DeploymentTotals & totals)
{
    const auto & cards = session.armies.at(armyIndex).cards;

    if (totals.detachment == 0)
    {
        return log.reject(LoadFailure::Damaged, "no detachments");
    }

    if ((totals.detachment < board::detachmentSlots) && !header.computerControlled && (cards.at(totals.detachment) != nullptr))
    {
        return log.reject(LoadFailure::Damaged, "only {} of its detachments are in the battle", totals.detachment);
    }

    return ((totals.deployed == 0) || log.expect("detachments", totals.detachment, totals.deployed)) &&
           ((header.moraleScore >= 0) || log.reject(LoadFailure::Damaged, "morale score {}", header.moraleScore));
}

bool restorePlayer(LoadLog & log, const SavedPlayer & saved, Game & game, int armyIndex)
{
    Session & session = game.session;
    const auto header = restorePlayerHeader(log, saved.player, session, armyIndex);

    if (!header)
    {
        return false;
    }

    DeploymentTotals totals;

    if (header->computerControlled && (session.campaignRegimentCount != 0))
    {
        // Use deployed strength, not the remaining morale score. In a counterattack
        // the computer buys first, before the human contributes to the cap.
        const auto & baseline = session.armies.front().baseline;
        const int strength = armyIndex != 0 ? std::accumulate(baseline.begin(), baseline.end(), 0) : 0;
        totals.deployed = deploymentCards(&game, &battleRegion(session)->enemy, strength, totals.indices);

        if (totals.deployed == 0)
        {
            return log.reject(LoadFailure::Damaged, "none of its detachments can be deployed");
        }
    }

    if (!restoreCompanies(log, saved, game, armyIndex, *header, totals) ||
        !validDeployment(log, session, armyIndex, *header, totals))
    {
        return false;
    }

    session.armies.at(armyIndex).moraleScore = std::min(header->moraleScore, totals.moraleScore);
    return true;
}

} // namespace

std::optional<std::vector<SavedPlayer>> capturePlayers(const Session & session)
{
    std::vector<SavedPlayer> players;

    for (int armyIndex = 0; armyIndex < session.armyCount; armyIndex++)
    {
        auto player = capturePlayer(session, armyIndex);

        if (!player)
        {
            return std::nullopt;
        }

        players.push_back(std::move(*player));
    }

    return players;
}

bool restorePlayers(LoadLog & log, std::span<const SavedPlayer> players, Game & game)
{
    Session & session = game.session;
    const bool quickBattle = (session.flags & session_flag::quickBattle) != 0;
    const size_t armies = players.size();

    if ((armies < 2) || (armies > (quickBattle ? session.armies.size() : 2)))
    {
        return log.reject(LoadFailure::Damaged, "{} armies", armies);
    }

    session.armyCount = static_cast<int>(armies);

    if (std::ranges::any_of(std::span{session.armies}.subspan(armies), &Army::human))
    {
        return log.reject(LoadFailure::Damaged, "{} armies, but more players", armies);
    }

    if (!log.inRange("current player", session.currentPlayer, 0, session.armyCount - 1))
    {
        return false;
    }

    for (int armyIndex = 0; armyIndex < session.armyCount; armyIndex++)
    {
        const Place place{log, "army", armyIndex + 1};

        if (!restorePlayer(log, players.subspan(armyIndex).front(), game, armyIndex))
        {
            return log.reject(LoadFailure::Damaged, "its values don't fit");
        }
    }

    return true;
}

} // namespace save_io
