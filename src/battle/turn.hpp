#pragma once

struct MatchState;

// The viewer's next unit that can still act, or -1. A previous index of -1 starts with the first unit.
[[nodiscard]] int eligibleUnit(const MatchState * session, int previous, bool shared);
