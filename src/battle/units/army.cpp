#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <cstddef>
#include <numeric>
#include <ranges>
#include <span>

bool isHuman(const Battlefield & battlefield, int side)
{
    return battlefield.armies.at(side).human;
}

bool isHotseat(const Battlefield & battlefield)
{
    return std::ranges::count(battlefield.armies, true, &Army::human) > 1;
}

int firstHuman(const Battlefield & battlefield)
{
    const auto * const army = std::ranges::find(battlefield.armies, true, &Army::human);
    return static_cast<int>(army - battlefield.armies.begin());
}

int nextHuman(const Battlefield & battlefield, int side)
{
    side++;

    while ((side < battlefield.armyCount) && !isHuman(battlefield, side))
    {
        side++;
    }

    return side;
}

void setOnlyHuman(Battlefield & battlefield, int side)
{
    for (int i = 0; Army & army : battlefield.armies)
    {
        army.human = i++ == side;
    }
}

bool hostile(const Battlefield & battlefield, int left, int right)
{
    return battlefield.armies.at(left).faction != battlefield.armies.at(right).faction;
}

bool defends(const Battlefield & battlefield, int side)
{
    return hostile(battlefield, 0, side);
}

unsigned teamMask(const Battlefield & battlefield, int side)
{
    unsigned mask = 0;

    for (int i = 0; i < battlefield.armyCount; i++)
    {
        mask |= hostile(battlefield, i, side) ? 0U : binary::bit(i);
    }

    return mask;
}

int nextArmy(const Battlefield & battlefield, int side)
{
    return (side + 1) % battlefield.armyCount;
}

int previousArmy(const Battlefield & battlefield, int side)
{
    return (side + battlefield.armyCount - 1) % battlefield.armyCount;
}

int teamPoints(const Battlefield & battlefield, int side)
{
    const auto armies = std::span{battlefield.armies}.first(static_cast<size_t>(battlefield.armyCount));
    const int faction = battlefield.armies.at(side).faction;
    return std::accumulate(armies.begin(),
                           armies.end(),
                           0,
                           [faction](int sum, const Army & army) { return army.faction == faction ? sum + army.points : sum; });
}

bool isContested(const Battlefield & battlefield)
{
    return std::ranges::all_of(std::views::iota(0, battlefield.armyCount),
                               [&battlefield](int side) { return teamPoints(battlefield, side) != 0; });
}
