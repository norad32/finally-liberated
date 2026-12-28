#pragma once

#include <cstdint>

struct Game;
struct Session;

void tickAnimation(Game * game, uint32_t now, int32_t elapsed);
void tickDeployment(Session & session, int elapsed);
