#pragma once

#include "fl/battle.hpp"
#include "fl/battle/command.hpp"
#include "fl/battle/unit.hpp"
#include <expected>

struct BattleGame;
struct MatchState;

std::expected<void, Rejection> embark(MatchState * s, Unit * unit, Unit * transport);
bool disembark(MatchState * session, const Unit * transport);
bool canDisembark(const MatchState * s, const Unit * unit, Position from, int x, int y, int facing);
bool restorePassengers(MatchState * s);
void transferTick(BattleGame * game, Unit * unit, int elapsed);
