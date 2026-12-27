#pragma once

struct Map;
struct Structure;

Structure * findStructure(Map * map, int x, int y);
bool damageObject(Map * map, Structure * structure);
bool updateCrater(Map * map, int x, int y, Structure * structure, char theme);
void markObjects(Map * map);
