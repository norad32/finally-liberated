#include "fl/battle/army.hpp"
#include "fl/battle/match.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <cstddef>
#include <numeric>
#include <ranges>
#include <span>

bool isHuman(const MatchState & match, int side)
{
    return match.armies.at(side).human;
}

bool isHotseat(const MatchState & match)
{
    return std::ranges::count(match.armies, true, &Army::human) > 1;
}

int firstHuman(const MatchState & match)
{
    const auto * const army = std::ranges::find(match.armies, true, &Army::human);
    return static_cast<int>(army - match.armies.begin());
}

int nextHuman(const MatchState & match, int side)
{
    side++;

    while ((side < match.army_count) && !isHuman(match, side))
    {
        side++;
    }

    return side;
}

void setOnlyHuman(MatchState & match, int side)
{
    for (int i = 0; Army & army : match.armies)
    {
        army.human = i++ == side;
    }
}

bool hostile(const MatchState & match, int left, int right)
{
    return match.armies.at(left).faction != match.armies.at(right).faction;
}

bool defends(const MatchState & match, int side)
{
    return hostile(match, 0, side);
}

unsigned teamMask(const MatchState & match, int side)
{
    unsigned mask = 0;

    for (int i = 0; i < match.army_count; i++)
    {
        mask |= hostile(match, i, side) ? 0U : binary::bit(i);
    }

    return mask;
}

int nextArmy(const MatchState & match, int side)
{
    return (side + 1) % match.army_count;
}

int previousArmy(const MatchState & match, int side)
{
    return (side + match.army_count - 1) % match.army_count;
}

int teamPoints(const MatchState & match, int side)
{
    const auto armies = std::span{match.armies}.first(static_cast<size_t>(match.army_count));
    const int faction = match.armies.at(side).faction;
    return std::accumulate(armies.begin(),
                           armies.end(),
                           0,
                           [faction](int sum, const Army & army) { return army.faction == faction ? sum + army.points : sum; });
}

bool isContested(const MatchState & match)
{
    return std::ranges::all_of(std::views::iota(0, match.army_count),
                               [&match](int side) { return teamPoints(match, side) != 0; });
}
