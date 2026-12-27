#pragma once

#include <cstdint>

struct Random;
struct MatchState;

// Covers units, armies, the map, shots, the turn and the dice.
[[nodiscard]] uint64_t stateHash(const MatchState & session, const Random & rng);
