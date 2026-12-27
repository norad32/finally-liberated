#pragma once

#include "fl/battle/command.hpp"
#include <expected>

struct MatchState;
struct Unit;

std::expected<void, Rejection> embark(MatchState * s, Unit * unit, Unit * transport);
bool disembark(MatchState * session, const Unit * transport);
bool restorePassengers(MatchState * s);
