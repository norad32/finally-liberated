#pragma once

struct Game;
struct Regiment;

// Sets up and deploys both armies of a tutorial or campaign battle.
[[nodiscard]] bool trainingForces(Game * game, const Regiment * enemy);
