#pragma once

struct MatchState;
struct Unit;

int hitChance(const MatchState * s, const Unit * a, const Unit * t, int slot);

namespace combat
{

// Call once the recoil has ended. It uses up launchers that hold a single shot.
void finishLaunch(Unit & unit);

} // namespace combat
