#pragma once

struct Battlefield;
struct Position;

bool checkStructures(Battlefield & battlefield);

void refreshStructures(Battlefield & battlefield, Position from, Position position);
