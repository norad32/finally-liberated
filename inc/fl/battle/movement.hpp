#pragma once

struct Battlefield;

// Marks the tiles in reach if the player asked for them. Returns true if the marks have changed.
bool updateRange(Battlefield & battlefield);

bool withinMovement(Battlefield & battlefield, int x, int y);

namespace map_input
{

void rotateSelected(Battlefield & battlefield, int direction);

} // namespace map_input
