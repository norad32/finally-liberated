#pragma once

struct BattleGame;
struct Fallen;
struct Unit;

namespace combat
{

void thinSquad(BattleGame & game, Unit & target);
void removeSquadMember(BattleGame & game, Unit & target, bool armed);
void removeAllSquadMembers(BattleGame & game, Unit & target, bool armed);
void casualty(BattleGame & game, Unit & unit, const char * site);
void impactLoss(BattleGame & game, Unit & unit, const char * site);

} // namespace combat

void withdrawLoss(BattleGame & game, Unit & unit);

namespace combat
{

void beginCrash(BattleGame & game, Unit & unit, Fallen & item);
bool advanceCrash(BattleGame & game, int fallenIndex, int elapsed);

} // namespace combat
