#pragma once

struct BattleGame;
struct Projectile;
struct Pulse;
struct Push;
struct Unit;

void launchPulsa(BattleGame & game, Unit & unit, Projectile & projectile);
void startPulse(BattleGame & game, const Projectile & shot);
void pulseDamage(BattleGame & game, const Pulse & pulse);
void landPush(BattleGame & game, Unit & unit, const Push & push);

namespace weapon
{

void detonatePulsa(BattleGame & game, Pulse & pulse);
// Returns false once the field is gone.
[[nodiscard]] bool finishExpandingPulsa(BattleGame & game, Pulse & pulse);

} // namespace weapon
