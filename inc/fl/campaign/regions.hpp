#pragma once

#include "fl/battle/limits.hpp"
#include <array>
#include <cstdint>

struct Catalog;
struct Random;
struct Reader;
struct Regiment;
struct Region;

bool readRegions(Reader * reader, std::array<Region, map_limits::regionCount> & regions, Random * rng, const Catalog * catalog);
bool readRegiment(Reader * reader, Regiment * dest, const Catalog * catalog);
bool readRegionalCompany(Reader * reader, Regiment * dest, int index, const uint8_t * army, const Catalog * catalog);
bool readDetachment(Reader * reader, Regiment * dest, int i, int j, const uint8_t * army, const Catalog * catalog);
