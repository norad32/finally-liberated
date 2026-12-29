#pragma once

struct BattleGame;
struct Unit;

namespace air_support
{

Unit * launchFlyer(BattleGame & game);
void recall(BattleGame & game);

} // namespace air_support
