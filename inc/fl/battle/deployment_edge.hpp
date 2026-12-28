#pragma once

struct Battlefield;
struct Tile;
struct Position;

Position armyEdge(const Battlefield & battlefield, int armyIndex);

Position boundaryTile(const Battlefield & battlefield, Position goal);

[[nodiscard]] bool isExitTile(const Tile * tile);
