#pragma once

struct Battlefield;
struct Position;

bool checkBuildings(Battlefield & battlefield);

void refreshBuildings(Battlefield & battlefield, Position from, Position position);
