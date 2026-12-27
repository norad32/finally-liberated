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
