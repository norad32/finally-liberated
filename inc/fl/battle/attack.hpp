#pragma once

struct Battlefield;
struct Unit;

int hitChance(const Battlefield & battlefield, const Unit & attacker, const Unit & target, int slot);

namespace combat
{

// Call once the recoil has ended. It uses up launchers that hold a single shot.
void finishLaunch(Unit & unit);

} // namespace combat
