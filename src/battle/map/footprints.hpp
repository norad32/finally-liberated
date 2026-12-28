#pragma once

struct Map;
struct Reader;
struct Structure;

struct FootprintTile
{
    int x;
    int y;
    int height; // In half levels.
    int crossings;
};

[[nodiscard]] FootprintTile nextFootprintTile(const Structure & structure, Reader & reader);

[[nodiscard]] bool isCrater(const Structure & structure);
Structure * findStructure(Map & map, int x, int y);
bool damageObject(Map & map, Structure * structure);
bool updateCrater(Map & map, int x, int y, Structure * structure, char theme);
void markObjects(Map & map);

bool readBuildings(const char * root, Map & map);
