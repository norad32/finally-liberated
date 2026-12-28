#pragma once

struct Catalogue;
struct Random;
struct Regiment;
struct Unit;

Regiment aiArmy(const Catalogue & catalogue, const Regiment & region, int armyType, int points, Random & rng);

void armAiUnit(const Catalogue & catalogue, Unit & unit, Random & rng);
