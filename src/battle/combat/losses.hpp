#pragma once

struct BattleGame;
struct Loss;
struct Unit;

namespace combat
{

void thinSquad(BattleGame & game, Unit & target);
void removeSquadMember(BattleGame & game, Unit & target, bool armed);
void removeAllSquadMembers(BattleGame & game, Unit & target, bool armed);
void applyLoss(BattleGame & game, Unit & unit, const char * site);
void impactLoss(BattleGame & game, Unit & unit, const char * site);

} // namespace combat

void withdrawLoss(BattleGame & game, Unit & unit);

namespace combat
{

void beginCrash(BattleGame & game, Unit & unit, Loss & item);
bool advanceCrash(BattleGame & game, int lossIndex, int elapsed);

} // namespace combat
