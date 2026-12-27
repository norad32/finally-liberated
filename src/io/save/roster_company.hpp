#pragma once

#include "io/save/roster_detachment.hpp"
#include <functional>

struct CampaignForce;

namespace save_io
{

struct RosterSource
{
    std::reference_wrapper<const PlayerRoster> roster;
    const CampaignForce * force{};
    int side{};

    [[nodiscard]] RosterKind kind(const Session & match) const;
};

void writeRosterCompanies(Writer & writer, const Session & match, RosterSource source, unsigned present);

} // namespace save_io
