#pragma once

#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include <cstdint>
#include <optional>

struct Map;
struct Unit;

int plotRange(Map & map, const Unit & unit, int * bank);
// The first tile on the way with a force field, or otherwise with a unit. Empty if the ground hides it.
[[nodiscard]] std::optional<Tile> traceField(const Map & map, Position start, Position end, bool field);
bool sightRay(const Map & map, int x, int y, int tx, int ty, int weight, int skip, uint8_t * linesOfSight);
int tileSight(const Map & map, int x, int y, int radius, int minimum, uint8_t * linesOfSight);
