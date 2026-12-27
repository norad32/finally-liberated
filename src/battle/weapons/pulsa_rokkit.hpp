#pragma once

struct BattleGame;
struct Projectile;
struct Pulse;
struct Push;
struct Unit;

void launchPulsa(BattleGame * g, Unit * unit, Projectile * p);
void startPulse(BattleGame * g, const Projectile * shot);
void pulseDamage(BattleGame * g, const Pulse * pulse);
void landPush(BattleGame * game, Unit * unit, const Push * push);
