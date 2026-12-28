#pragma once

#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include <cstdint>
#include <optional>

struct Map;
struct Position;

[[nodiscard]] std::optional<TilePosition>
traceShotObstruction(const Map & map, Position start, Position end, bool checkDeflectorShields);
bool sightRay(const Map & map, int x, int y, int tx, int ty, int weight, int skip, uint8_t * linesOfSight);
int tileSight(const Map & map, int x, int y, int radius, int minimum, uint8_t * linesOfSight);
