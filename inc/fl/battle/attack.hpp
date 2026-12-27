#pragma once

#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"

struct Battle;
struct BattleGame;
struct MatchState;

void chargeTarget(BattleGame * game, Unit * attacker, const Unit * target);
void startCloseCombat(BattleGame * g, Unit * left);
void advanceCloseCombat(BattleGame * g, int elapsed);
int hitChance(const MatchState * s, const Unit * a, const Unit * t, int slot);
// Rating a Weirdboy Tower rolls dice, as in the original.
[[nodiscard]] int targetValue(const MatchState & session, Dice dice, const Unit * attacker, const Unit * target, int slot);
bool fireBank(BattleGame * g, Unit * left, Unit * target, int bank, bool isSnapFire);
void chooseTarget(MatchState * s, Unit * unit, bool cycle);
// Both return false if the unit neither fires nor turns to fire.
bool fireSelected(BattleGame * g, const char * site);
bool fireCell(BattleGame * g, Position cell);
bool snapFire(BattleGame * g, Unit * target);
void releaseMisses(Battle * b);
void withdrawLoss(BattleGame * game, Unit * unit);

namespace combat_effects
{

bool shieldHit(BattleGame * game, Unit * unit, const Weapon * weapon, bool apply);
void launch(BattleGame * game, Unit * left, Unit * target, int slot, int previous, Position * cell);
void beginCrash(BattleGame & game, Unit & unit, Fallen & item);
bool advanceCrash(BattleGame & game, int fallenIndex, int elapsed);

} // namespace combat_effects
