#pragma once

struct Unit;

namespace combat
{

// Call once the recoil has ended. It uses up launchers that hold a single shot.
void finishLaunch(Unit & unit);
void tickRecoil(Unit & unit, int elapsed);

} // namespace combat
