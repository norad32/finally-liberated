#pragma once

#include "fl/battle.hpp"
#include "fl/runtime.hpp"
#include <optional>

struct BattleGame;
struct DetachmentCard;
struct MatchState;
struct Unit;

void addDetachment(BattleGame * g, int side, const DetachmentCard * card, int detachment, const Regiment::Strip * strip);
// With a random stream, squads scatter as they are placed. Armies that are ready to act also
// roll their movement.
bool deployForce(MatchState * s, int side, Random * rng = nullptr, bool sharedTurn = false);
void refreshAllowance(Unit * unit, int round, std::optional<Dice> dice);
bool placeSelected(MatchState * session, int x, int y, int direction);
bool canPlace(const MatchState * session, int x, int y);
[[nodiscard]] bool withinZoneLimits(const MatchState & session, int side);
