#pragma once

struct Battle;
struct Projectile;

namespace flight
{

void fly(Battle * battle, Projectile * projectile, int angle, int tx, int ty, int span);
void stepProjectile(Battle * battle, Projectile * projectile, int elapsed);

} // namespace flight
