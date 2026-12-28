#pragma once

#include "fl/io/save/save_game.hpp"
#include "io/save/roster_detachment.hpp"
#include <functional>

struct CampaignForce;

namespace save_io
{

struct RosterSource
{
    std::reference_wrapper<const RegimentRoster> roster;
    const CampaignForce * force{};
    int armyIndex{};

    [[nodiscard]] RosterKind kind(const Session & session) const;
};

[[nodiscard]] std::optional<std::vector<SavedRosterCompany>>
captureRosterCompanies(const Session & session, RosterSource source, unsigned present);

} // namespace save_io
