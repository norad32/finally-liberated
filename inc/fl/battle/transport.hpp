#pragma once

#include "fl/battle/command.hpp"
#include <expected>

struct Battlefield;
struct Unit;

std::expected<void, Rejection> embark(Battlefield & battlefield, Unit & unit, Unit & transport);
bool disembark(Battlefield & battlefield, const Unit & transport);
bool restorePassengers(Battlefield & battlefield);
