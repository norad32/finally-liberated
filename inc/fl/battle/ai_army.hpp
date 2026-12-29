#pragma once

struct Catalogue;
struct Random;
struct Regiment;
struct Unit;

Regiment aiArmy(const Catalogue & catalogue, const Regiment & region, int armyType, int resourcePoints, Random & random);

void armAiUnit(const Catalogue & catalogue, Unit & unit, Random & random);
