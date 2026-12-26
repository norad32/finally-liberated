#pragma once

struct Catalog;
struct Random;
struct Regiment;
struct Unit;

// The AI's Quick Battle army. It uses the companies and starting positions of a campaign region.
Regiment aiArmy(const Catalog & catalog, const Regiment & region, int faction, int points, Random & rng);

// Rolls for each weapon that a player would choose before the battle.
void armAiUnit(const Catalog & catalog, Unit & unit, Random & rng);
