#pragma once

struct Unit;

bool rotateUnit(Unit & unit, int direction, bool moving);

[[nodiscard]] int nextFacing(int facing, int goal);
