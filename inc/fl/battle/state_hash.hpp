#pragma once

#include <cstdint>

struct Random;
struct Battlefield;

[[nodiscard]] uint64_t stateHash(const Battlefield & battlefield, const Random & random);
