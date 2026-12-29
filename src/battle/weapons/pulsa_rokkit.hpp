#pragma once

struct BattleGame;
struct Projectile;
struct MovingBarrage;
struct Push;
struct Unit;

void pulseDamage(BattleGame & game, const MovingBarrage & pulse);
void landPush(BattleGame & game, Unit & unit, const Push & push);

namespace weapon
{

void detonatePulsa(BattleGame & game, MovingBarrage & pulse);
[[nodiscard]] bool finishExpandingPulsa(BattleGame & game, MovingBarrage & pulse);

} // namespace weapon
