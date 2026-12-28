#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <numeric>
#include <ranges>
#include <span>

int detachmentExperience(const Battlefield & battlefield, int armyIndex, int detachment)
{
    return (armyIndex == battlefield.viewer) && (battlefield.campaignRegimentCount != 0)
               ? battlefield.armies.at(armyIndex).roster.experience.at(detachment)
               : 1;
}

void clearDefeatedArmy(Battlefield & battlefield, int armyIndex)
{
    int & moraleScore = battlefield.armies.at(armyIndex).moraleScore;

    for (int i = 0; i < battlefield.count; i++)
    {
        if ((battlefield.units.at(i).armyIndex == armyIndex) && battlefield.units.at(i).isActive())
        {
            return;
        }
    }

    moraleScore = 0;
}

bool isHuman(const Battlefield & battlefield, int armyIndex)
{
    return battlefield.armies.at(armyIndex).human;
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

int nextHuman(const Battlefield & battlefield, int armyIndex)
{
    armyIndex++;

    while ((armyIndex < battlefield.armyCount) && !isHuman(battlefield, armyIndex))
    {
        armyIndex++;
    }

    return armyIndex;
}

void setOnlyHuman(Battlefield & battlefield, int armyIndex)
{
    for (int i = 0; Army & army : battlefield.armies)
    {
        army.human = i++ == armyIndex;
    }
}

bool hostile(const Battlefield & battlefield, int left, int right)
{
    return battlefield.armies.at(left).armyType != battlefield.armies.at(right).armyType;
}

bool defends(const Battlefield & battlefield, int armyIndex)
{
    return hostile(battlefield, 0, armyIndex);
}

unsigned sideMask(const Battlefield & battlefield, int armyIndex)
{
    unsigned mask = 0;

    for (int i = 0; i < battlefield.armyCount; i++)
    {
        mask |= hostile(battlefield, i, armyIndex) ? 0U : binary::bit(i);
    }

    return mask;
}

int nextArmy(const Battlefield & battlefield, int armyIndex)
{
    return (armyIndex + 1) % battlefield.armyCount;
}

int previousArmy(const Battlefield & battlefield, int armyIndex)
{
    return (armyIndex + battlefield.armyCount - 1) % battlefield.armyCount;
}

int sideMoraleScore(const Battlefield & battlefield, int armyIndex)
{
    const auto armies = std::span{battlefield.armies}.first(static_cast<size_t>(battlefield.armyCount));
    const int armyType = battlefield.armies.at(armyIndex).armyType;
    return std::accumulate(armies.begin(),
                           armies.end(),
                           0,
                           [armyType](int sum, const Army & army)
                           { return army.armyType == armyType ? sum + army.moraleScore : sum; });
}

bool isContested(const Battlefield & battlefield)
{
    return std::ranges::all_of(std::views::iota(0, battlefield.armyCount),
                               [&battlefield](int armyIndex) { return sideMoraleScore(battlefield, armyIndex) != 0; });
}
