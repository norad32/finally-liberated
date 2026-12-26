#include "fl/battle/army.hpp"
#include "fl/session.hpp"
#include <algorithm>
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

int nextArmy(int side)
{
    return (side + 1) % game_limits::armies;
}

int teamPoints(const MatchState & match, int side)
{
    const auto armies = std::span{match.armies}.first(game_limits::armies);
    const int faction = match.armies.at(side).faction;
    return std::accumulate(armies.begin(),
                           armies.end(),
                           0,
                           [faction](int sum, const Army & army) { return army.faction == faction ? sum + army.points : sum; });
}

bool isContested(const MatchState & match)
{
    return std::ranges::all_of(std::views::iota(0, game_limits::armies),
                               [&match](int side) { return teamPoints(match, side) != 0; });
}
