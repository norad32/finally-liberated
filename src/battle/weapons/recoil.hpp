#pragma once

struct BattleGame;
struct Unit;

namespace combat
{

void tickRecoil(Unit & unit, int elapsed);
void startRecoil(const BattleGame & game, Unit & unit, int bank);
void startCharge(const BattleGame & game, Unit & unit);

} // namespace combat
