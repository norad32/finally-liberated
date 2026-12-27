#pragma once

struct BattleGame;
struct Fallen;
struct Unit;

namespace combat
{

// Leaves one member of a squad, so that its loss can be handled separately.
void thinSquad(BattleGame & game, Unit * target);
void removeMember(BattleGame & game, Unit * target, bool armed);
void removeAllMembers(BattleGame & game, Unit * target, bool armed);
void casualty(BattleGame & game, Unit * unit, const char * site);
void impactLoss(BattleGame & game, Unit * unit, const char * site);

} // namespace combat

void withdrawLoss(BattleGame * game, Unit * unit);

namespace combat_effects
{

void beginCrash(BattleGame & game, Unit & unit, Fallen & item);
bool advanceCrash(BattleGame & game, int fallenIndex, int elapsed);

} // namespace combat_effects
