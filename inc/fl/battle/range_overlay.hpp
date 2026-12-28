#pragma once

struct Battlefield;
struct Map;
struct Unit;

bool updateRange(Battlefield & battlefield);

bool withinMovement(Battlefield & battlefield, int x, int y);

int plotRange(Map & map, const Unit & unit, int * bank);
