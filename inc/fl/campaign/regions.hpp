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
                 Random * random,
                 const Catalogue * catalogue);
bool readRegiment(Reader * reader, Regiment * destination, const Catalogue * catalogue);
bool readRegionalCompany(Reader * reader, Regiment * destination, int index, const uint8_t * army, const Catalogue * catalogue);
bool readDetachment(Reader * reader, Regiment * destination, int i, int j, const uint8_t * army, const Catalogue * catalogue);
