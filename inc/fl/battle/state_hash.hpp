#pragma once

#include <cstdint>

struct Random;
struct Session;

// A fingerprint of everything that decides how a battle goes on. It leaves out poses, sounds and
// the view, so two runs with the same orders and dice give the same value.
[[nodiscard]] uint64_t stateHash(const Session & session, const Random & rng);
