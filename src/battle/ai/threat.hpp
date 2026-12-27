#pragma once

#include <cstdint>

struct Map;
struct Battlefield;
struct Position;
struct Unit;

int threatInLineOfSight(const Battlefield & battlefield, int side, const uint8_t * threats);
void targetSight(const Map & map, const Unit & unit, Position target, uint8_t * threats);
void accumulateUnitSight(const Map & map, const Unit & units, int count, uint8_t * threats);
void enemySight(const Battlefield & battlefield, int viewer, uint8_t * threats);
int threatPressure(const Battlefield & battlefield, int viewer, const uint8_t * threats);
