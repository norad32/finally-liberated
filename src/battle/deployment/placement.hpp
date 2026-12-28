#pragma once

struct Battlefield;
struct Unit;

[[nodiscard]] bool canDeployAt(const Battlefield & battlefield, const Unit & unit, int x, int y);

void placeFlyer(const Battlefield & battlefield, Unit & unit);
