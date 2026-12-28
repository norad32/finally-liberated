#pragma once

struct Unit;
struct UnitView;

namespace combat
{

void tickRecoil(Unit & unit, int elapsed);
void startRecoil(Unit & unit, UnitView & unitView, int bank);
void startCharge(Unit & unit, UnitView & unitView);

} // namespace combat
