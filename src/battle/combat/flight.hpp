#pragma once

struct Battle;
struct Drop;
struct Flight;
struct Projectile;
struct Unit;

class EventSink;

namespace weapon
{

void fly(Battle & battle, Projectile & projectile, int angle, int tx, int ty, int span);
// Shows a missed shot flying on, if there is room.
void leaveTrail(Battle & battle, const Projectile & shot);
void stepProjectile(const Battle & battle, const EventSink & events, Projectile & projectile, int elapsed);

} // namespace weapon

bool advanceDrop(const Unit & unit, Flight & flight, Drop & drop, int elapsed);
