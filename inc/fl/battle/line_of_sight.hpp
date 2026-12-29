#pragma once

#include "fl/buffer.hpp"
#include <cstdint>

struct Battlefield;
struct Map;
struct Unit;

bool hasLineOfSight(const Map & map, int x, int y, int z, int tx, int ty, int tz);
[[nodiscard]] bool hasLineOfSight(const Map & map, const Unit & from, const Unit & to);

void updateLinesOfSight(Battlefield & battlefield, Unit & movingUnit);

int sightHeight(const Unit & unit);
void clearLinesOfSight(Battlefield & battlefield, unsigned armies);
storage::Buffer<uint8_t> createSight(int width, int height);
