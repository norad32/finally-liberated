#pragma once

#include "fl/battle/limits.hpp"
#include <array>
#include <cstdint>

struct Catalogue;
struct Random;
struct Reader;
struct Regiment;
struct Region;

bool readRegions(Reader * reader,
                 std::array<Region, map_limits::regionCount> & regions,
                 Random * rng,
                 const Catalogue * catalogue);
bool readRegiment(Reader * reader, Regiment * dest, const Catalogue * catalogue);
bool readRegionalCompany(Reader * reader, Regiment * dest, int index, const uint8_t * army, const Catalogue * catalogue);
bool readDetachment(Reader * reader, Regiment * dest, int i, int j, const uint8_t * army, const Catalogue * catalogue);
