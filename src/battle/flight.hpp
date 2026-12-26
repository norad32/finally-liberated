#pragma once

struct Battle;
struct Projectile;
class EventSink;

namespace flight
{

void fly(Battle & battle, Projectile * projectile, int angle, int tx, int ty, int span);
void stepProjectile(const Battle & battle, const EventSink & events, Projectile * projectile, int elapsed);

} // namespace flight
