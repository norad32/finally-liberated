#pragma once

struct Map;
struct Reader;
struct Building;

struct FootprintTile
{
    int x;
    int y;
    int height; // In half levels.
    int crossings;
};

[[nodiscard]] FootprintTile nextFootprintTile(const Building & building, Reader & reader);

[[nodiscard]] bool isCrater(const Building & building);
Building * findBuilding(Map & map, int x, int y);
bool damageObject(Map & map, Building * building);
bool updateCrater(Map & map, int x, int y, Building * building, char theme);
void markObjects(Map & map);

bool readBuildings(const char * root, Map & map);
