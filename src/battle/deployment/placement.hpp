#pragma once

struct Battlefield;
struct Unit;

// Whether the tile is free and inside one of the army's zones.
[[nodiscard]] bool canDeployAt(const Battlefield & battlefield, const Unit & unit, int x, int y);

void placeAircraft(const Battlefield & battlefield, Unit & unit);
