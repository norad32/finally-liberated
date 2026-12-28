#pragma once

struct Battlefield;
struct Cell;
struct Position;

Position armyEdge(const Battlefield & battlefield, int side);

Position boundaryCell(const Battlefield & battlefield, Position goal);

[[nodiscard]] bool isExitTile(const Cell * cell);
