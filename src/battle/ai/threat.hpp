#pragma once

#include <cstdint>

struct Map;
struct MatchState;
struct Position;
struct Unit;

int threatInLineOfSight(const MatchState * s, int side, const uint8_t * field);
void targetSight(const Map * map, const Unit * unit, Position target, uint8_t * field);
void accumulateUnitSight(const Map * map, const Unit * units, int count, uint8_t * field);
void enemySight(const MatchState * s, int viewer, uint8_t * field);
int fieldPressure(const MatchState * s, int viewer, const uint8_t * field);
