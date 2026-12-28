#pragma once

struct Battlefield;
struct Unit;

[[nodiscard]] bool canDeployAt(const Battlefield & battlefield, const Unit & unit, int x, int y);

void placeAircraft(const Battlefield & battlefield, Unit & unit);
