#pragma once

#include "fl/battle.hpp"
#include "fl/runtime.hpp"
#include <optional>

struct BattleGame;
struct DetachmentCard;
struct Battlefield;
struct Unit;

void addDetachment(BattleGame & game, int side, const DetachmentCard & card, int detachment, const Regiment::Strip * strip);
// With a random stream, squads scatter as they are placed. Armies that are ready to act also
// roll their movement.
bool deployForce(Battlefield & battlefield, int side, Random * rng = nullptr, bool sharedTurn = false);
void refreshAllowance(Unit & unit, int round, std::optional<Dice> dice);
bool placeSelected(Battlefield & battlefield, int x, int y, int direction);
bool canPlace(const Battlefield & battlefield, int x, int y);
[[nodiscard]] bool withinZoneLimits(const Battlefield & battlefield, int side);
