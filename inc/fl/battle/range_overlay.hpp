#pragma once

struct Battlefield;
struct Map;
struct Unit;

// Marks the tiles in reach if the player asked for them. Returns true if the marks have changed.
bool updateRange(Battlefield & battlefield);

bool withinMovement(Battlefield & battlefield, int x, int y);

int plotRange(Map & map, const Unit & unit, int * bank);
