#pragma once

struct File;
struct Map;
struct Surface;

void drawTerrain(Surface * surface, const Map * map, int left, int top, int zoom, bool grid, File font);
bool pickTile(const Map * map, int left, int top, int zoom, int px, int py, int * x, int * y);
