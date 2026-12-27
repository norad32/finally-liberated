#pragma once

#include <cstdint>

struct Map;
struct Unit;

int plotRange(Map * map, const Unit * unit, int * bank);
bool traceField(const Map * map, int x, int y, int tx, int ty, int * hitX, int * hitY, bool field);
bool sightRay(const Map * map, int x, int y, int tx, int ty, int weight, int skip, uint8_t * linesOfSight);
int tileSight(const Map * map, int x, int y, int radius, int minimum, uint8_t * linesOfSight);
