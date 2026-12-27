#pragma once

struct Unit;

bool rotateUnit(Unit & unit, int direction, bool moving);

[[nodiscard]] int nextHeading(int heading, int goal);
