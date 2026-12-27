#pragma once

struct Map;
struct Structure;

// A crater left by a missile or shell.
[[nodiscard]] bool isCrater(const Structure & structure);
Structure * findStructure(Map & map, int x, int y);
bool damageObject(Map & map, Structure * structure);
bool updateCrater(Map & map, int x, int y, Structure * structure, char theme);
void markObjects(Map & map);
