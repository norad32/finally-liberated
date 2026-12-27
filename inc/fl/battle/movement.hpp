#pragma once

struct MatchState;

// Marks the tiles in reach if the player asked for them. Returns true if the marks have changed.
bool updateRange(MatchState * session);

bool withinMovement(MatchState * session, int x, int y);

namespace map_input
{

void turnSelected(MatchState & session, int direction);

} // namespace map_input
