#pragma once

struct Battle;
struct Projectile;
struct Unit;

class EventSink;

namespace flight
{

void fly(Battle & battle, Projectile * projectile, int angle, int tx, int ty, int span);
// Shows a missed shot flying on, if there is room.
void leaveTrail(Battle & battle, const Projectile & shot);
void stepProjectile(const Battle & battle, const EventSink & events, Projectile * projectile, int elapsed);

} // namespace flight

bool advanceDrop(const Unit * unit, Projectile * projectile, int elapsed);
