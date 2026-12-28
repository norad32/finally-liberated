#pragma once

#include "fl/core/input.hpp"

struct Game;

bool playCinematic(Game * game, const char * name);
bool cinematicSkip(Input input);
