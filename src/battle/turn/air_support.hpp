#pragma once

struct BattleGame;
struct Battlefield;
struct Unit;

namespace air_support
{

Unit * launchAircraft(BattleGame & game);
void recall(Battlefield & battlefield);

} // namespace air_support
