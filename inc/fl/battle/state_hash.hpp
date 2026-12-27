#pragma once

#include <cstdint>

struct Random;
struct Battlefield;

// Covers units, armies, the map, shots, the turn and the dice.
[[nodiscard]] uint64_t stateHash(const Battlefield & battlefield, const Random & rng);
