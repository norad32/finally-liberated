#pragma once

struct Unit;

[[nodiscard]] bool weaponDisabled(const Unit * unit, int slot);
void weaponBounds(const Unit * unit, int * maximum, int * minimum);
