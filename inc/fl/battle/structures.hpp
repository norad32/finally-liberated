#pragma once

struct Battlefield;
struct Position;

// Returns true if a structure has to be drawn differently.
bool checkStructures(Battlefield & battlefield);

void refreshStructures(Battlefield & battlefield, Position from, Position position);
