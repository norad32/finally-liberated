#pragma once

struct Catalog;
struct Random;
struct Regiment;
struct Unit;

// The computer's Quick Battle army. It uses the companies and starting positions of a campaign region.
Regiment computerArmy(const Catalog & catalog, const Regiment & region, int faction, int points, Random & rng);

// Rolls for each weapon that a player would choose before the battle.
void armComputerUnit(const Catalog & catalog, Unit & unit, Random & rng);
