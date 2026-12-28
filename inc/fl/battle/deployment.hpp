#pragma once

#include "fl/battle/region.hpp"
#include "fl/runtime.hpp"

struct BattleGame;
struct Battlefield;
struct DetachmentCard;

void addDetachment(BattleGame & game,
                   int armyIndex,
                   const DetachmentCard & card,
                   int detachment,
                   const Regiment::Strip * strip);
// With a random stream, squad members get random offsets during placement. Armies that are ready to act also
// roll their movement.
bool deployArmy(Battlefield & battlefield, int armyIndex, Random * random = nullptr, bool playMode = false);
bool placeSelected(Battlefield & battlefield, int x, int y, int direction);
bool canPlace(const Battlefield & battlefield, int x, int y);
[[nodiscard]] bool withinDeploymentAreaLimits(const Battlefield & battlefield, int armyIndex);
