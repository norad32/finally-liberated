#pragma once

#include "fl/core/input.hpp"

struct Game;

bool playMovie(Game * game, const char * name);
bool movieSkip(Input input);
