#pragma once

struct Catalog;
struct Random;
struct Regiment;
struct Unit;

Regiment aiArmy(const Catalog & catalog, const Regiment & region, int armyType, int points, Random & rng);

void armAiUnit(const Catalog & catalog, Unit & unit, Random & rng);
