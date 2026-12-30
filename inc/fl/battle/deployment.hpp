#pragma once

#include "fl/battle/region.hpp"
#include "fl/runtime.hpp"
#include <cstdint>
#include <span>

struct BattleGame;
struct Battlefield;
struct DetachmentCard;

enum class ArmyComposition : uint8_t
{
    Ready,
    StrikeCraftOnly,
    TooLargeForRelief,
};

[[nodiscard]] ArmyComposition
checkArmy(const Battlefield & battlefield, int armyIndex, std::span<const DetachmentCard * const> cards);

void addDetachment(BattleGame & game,
                   int armyIndex,
                   const DetachmentCard & card,
                   int detachment,
                   const Regiment::Strip * strip);
// With a random stream, squad members get random offsets during placement. Armies that are ready to act also
// roll their movement.
bool deployArmy(Battlefield & battlefield, int armyIndex, Random * random = nullptr, bool playMode = false);
bool placeSelected(Battlefield & battlefield, int x, int y, int facing);
bool canPlace(const Battlefield & battlefield, int x, int y);
[[nodiscard]] bool withinDeploymentAreaLimits(const Battlefield & battlefield, int armyIndex);
