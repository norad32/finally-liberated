#pragma once

#include <cstdint>

struct Random;
struct Session;

// Covers units, armies, the map, shots, the turn and the dice.
[[nodiscard]] uint64_t stateHash(const Session & session, const Random & rng);
