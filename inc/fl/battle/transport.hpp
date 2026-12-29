#pragma once

#include "fl/battle/battle_order.hpp"
#include <expected>

struct BattleGame;
struct Battlefield;
struct Unit;

std::expected<void, Rejection> embark(Battlefield & battlefield, Unit & unit, Unit & transport);
bool disembark(Battlefield & battlefield, const Unit & transport);
bool restorePassengers(Battlefield & battlefield);

void transferTick(BattleGame & game, Unit & unit, int elapsed);
