#pragma once

struct Session;
struct Projectile;

namespace flight
{

void fly(const Session & session, Projectile * projectile, int angle, int tx, int ty, int span);
void stepProjectile(const Session & session, Projectile * projectile, int elapsed);

} // namespace flight
