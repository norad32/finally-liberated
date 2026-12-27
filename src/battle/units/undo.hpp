#pragma once

struct MatchState;

// The moves so far can't be undone any more.
void cancelUndo(MatchState & session);
