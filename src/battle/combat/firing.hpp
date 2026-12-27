#pragma once

struct Battle;
struct BattleGame;
struct Position;
struct Unit;

namespace combat
{

void tickRecoil(Unit & unit, int elapsed);

} // namespace combat

bool fireBank(BattleGame * g, Unit * left, Unit * target, int bank, bool isSnapFire);
// Both return false if the unit neither fires nor turns to fire.
bool fireSelected(BattleGame * g, const char * site);
bool fireCell(BattleGame * g, Position cell);
bool snapFire(BattleGame * g, Unit * target);
void releaseMisses(Battle * b);
